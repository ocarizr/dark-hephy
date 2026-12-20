#include "darkhephy/artifacts/artifacts.hpp"
#include "artifact_manifest.hpp"
#include "artifact_publication_stage.hpp"
#include "artifact_receipts.hpp"
#include "artifact_zip_io.hpp"
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <darkhephy/platform_contracts/effects.hpp>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>

#include <bcrypt.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")
#endif

namespace fs = std::filesystem;

namespace dh::artifacts
{
namespace
{

std::string utf8(const fs::path &path)
{
    auto value = path.generic_u8string();
    return {value.begin(), value.end()};
}

bool same_component(const fs::path &left, const fs::path &right)
{
#ifdef _WIN32
    const auto l = left.generic_wstring();
    const auto r = right.generic_wstring();
    return CompareStringOrdinal(l.c_str(), -1, r.c_str(), -1, TRUE) == CSTR_EQUAL;
#else
    return left == right;
#endif
}

enum class PathKind
{
    Missing,
    Directory,
    File,
};

#ifdef _WIN32
// Long-path spelling is applied only after path validation. It also gives rename the
// same trailing-dot and device-name semantics as the file operations.
#endif

PathKind inspect_path(const fs::path &path)
{
#ifdef _WIN32
    const auto attributes = GetFileAttributesW(platform::native_path_for_io(path).c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        const auto error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
        {
            return PathKind::Missing;
        }

        throw fs::filesystem_error("Cannot inspect artifact path", path,
                                   std::error_code(static_cast<int>(error), std::system_category()));
    }

    if (attributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE))
    {
        throw std::invalid_argument("Linked or special artifact path: " + utf8(path));
    }

    return (attributes & FILE_ATTRIBUTE_DIRECTORY) ? PathKind::Directory : PathKind::File;
#else
    const auto status = fs::symlink_status(path);
    if (!fs::exists(status))
    {
        return PathKind::Missing;
    }

    if (fs::is_directory(status))
    {
        return PathKind::Directory;
    }

    if (fs::is_regular_file(status))
    {
        return PathKind::File;
    }

    throw std::invalid_argument("Linked or special artifact path: " + utf8(path));
#endif
}

// UNC server names are path roots. The first component selects the share.
bool is_share_root(const fs::path &path)
{
#ifdef _WIN32
    const auto name = path.root_name().generic_wstring();
    const auto relative = path.relative_path();
    return name.starts_with(L"//") && relative == relative.filename();
#else
    (void)path;
    return false;
#endif
}

void check_directories(const fs::path &path, bool must_exist)
{
    auto current = path.root_path();
    for (const auto &component : path.relative_path())
    {
        validate_path_component(utf8(component));
        current /= component;
        // GetFileAttributes does not handle bare UNC share roots.
        if (is_share_root(current))
        {
            continue;
        }

        const auto kind = inspect_path(current);
        if (kind == PathKind::File || (must_exist && kind != PathKind::Directory))
        {
            throw std::invalid_argument("Expected an artifact directory: " + utf8(current));
        }
    }
}

#ifdef _WIN32
constexpr std::string_view private_directory = ".darkhephy-staging-v1";
constexpr std::string_view staging_marker = ".owner-v1";
constexpr std::string_view lock_filename = ".darkhephy-publish-v1.lock";
constexpr size_t copy_buffer_bytes = 1024 * 1024;
constexpr auto lock_timeout = std::chrono::minutes(15);
constexpr auto lock_poll_interval = std::chrono::milliseconds(100);

[[noreturn]] void windows_error(const char *message, const fs::path &path, DWORD error = GetLastError())
{
    throw fs::filesystem_error(message, path,
                               std::error_code(static_cast<int>(error), std::system_category()));
}

class DirectoryPins
{
  public:
    explicit DirectoryPins(const fs::path &root, bool create = true)
    {
        try
        {
            auto current = root.root_path();
            for (const auto &component : root.relative_path())
            {
                validate_path_component(utf8(component));
                current /= component;
                if (create && !is_share_root(current) && inspect_path(current) == PathKind::Missing)
                {
                    fs::create_directory(current);
                }

                pin(current);
            }
        }
        catch (...)
        {
            close();
            throw;
        }
    }

    ~DirectoryPins()
    {
        close();
    }

    DirectoryPins(const DirectoryPins &) = delete;
    DirectoryPins &operator=(const DirectoryPins &) = delete;

    void pin(const fs::path &directory)
    {
        const auto handle = CreateFileW(platform::native_path_for_io(directory).c_str(), FILE_READ_ATTRIBUTES,
                                        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (handle == INVALID_HANDLE_VALUE)
        {
            windows_error("Cannot pin artifact directory", directory);
        }

        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(handle, &info) ||
            !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
            (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
        {
            CloseHandle(handle);
            throw std::invalid_argument("Unsafe artifact directory: " + utf8(directory));
        }

        try
        {
            handles.push_back(handle);
        }
        catch (...)
        {
            CloseHandle(handle);
            throw;
        }
    }

  private:
    void close() noexcept
    {
        for (const auto handle : handles)
        {
            CloseHandle(handle);
        }
    }

    std::vector<HANDLE> handles;
};

class File
{
  public:
    File(const fs::path &path, DWORD access, DWORD sharing, DWORD disposition)
        : handle(CreateFileW(platform::native_path_for_io(path).c_str(), access, sharing, nullptr,
                             disposition, FILE_FLAG_OPEN_REPARSE_POINT, nullptr))
    {
        if (handle == INVALID_HANDLE_VALUE)
        {
            windows_error("Cannot open artifact file", path);
        }

        BY_HANDLE_FILE_INFORMATION info{};
        if (GetFileType(handle) != FILE_TYPE_DISK || !GetFileInformationByHandle(handle, &info) ||
            (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) ||
            info.nNumberOfLinks != 1)
        {
            CloseHandle(handle);
            throw std::invalid_argument("Unsafe artifact file or hard link: " + utf8(path));
        }
    }

    ~File()
    {
        CloseHandle(handle);
    }

    File(const File &) = delete;
    File &operator=(const File &) = delete;

    HANDLE get() const
    {
        return handle;
    }

  private:
    HANDLE handle;
};

class Sha256 final : public FileHash
{
  public:
    Sha256()
    {
        if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0)
        {
            throw std::runtime_error("Cannot open SHA-256 provider");
        }

        if (BCryptCreateHash(algorithm, &handle, nullptr, 0, nullptr, 0, 0) != 0)
        {
            BCryptCloseAlgorithmProvider(algorithm, 0);
            throw std::runtime_error("Cannot create SHA-256 digest");
        }
    }

    ~Sha256() override
    {
        BCryptDestroyHash(handle);
        BCryptCloseAlgorithmProvider(algorithm, 0);
    }

    Sha256(const Sha256 &) = delete;
    Sha256 &operator=(const Sha256 &) = delete;

    void add(std::span<const unsigned char> bytes) override
    {
        if (BCryptHashData(handle, const_cast<unsigned char *>(bytes.data()),
                           static_cast<ULONG>(bytes.size()), 0) != 0)
        {
            throw std::runtime_error("Cannot hash artifact data");
        }
    }

    std::string finish() override
    {
        std::array<unsigned char, sha256_bytes> digest{};
        if (BCryptFinishHash(handle, digest.data(), static_cast<ULONG>(digest.size()), 0) != 0)
        {
            throw std::runtime_error("Cannot finish SHA-256 digest");
        }

        std::string result;
        result.reserve(digest.size() * 2);
        for (const auto byte : digest)
        {
            result += lower_hex[byte >> 4];
            result += lower_hex[byte & 15];
        }

        return result;
    }

  private:
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE handle = nullptr;
};

void write_bytes(const File &file, const void *data, DWORD count, const fs::path &path)
{
    DWORD written = 0;
    if (!WriteFile(file.get(), data, count, &written, nullptr) || written != count)
    {
        throw std::runtime_error("Incomplete artifact write: " + utf8(path));
    }
}

void flush_file(const File &file, const fs::path &path)
{
    if (!FlushFileBuffers(file.get()))
    {
        windows_error("Cannot flush artifact data", path);
    }
}

FileEvidence stream_open_file(const File &read, const fs::path &source, const fs::path &target,
                              const std::function<void()> &checkpoint)
{
    std::optional<File> write;
    if (!target.empty())
    {
        write.emplace(target, GENERIC_WRITE, 0, CREATE_NEW);
    }

    EvidenceStream stream;
    stream.read = [&](std::span<unsigned char> buffer) {
        DWORD count = 0;
        if (!ReadFile(read.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr))
        {
            windows_error("Cannot read artifact data", source);
        }

        return count;
    };
    if (write)
    {
        stream.write = [&](std::span<const unsigned char> bytes) {
            write_bytes(*write, bytes.data(), static_cast<std::uint32_t>(bytes.size()), target);
        };
        stream.flush = [&] { flush_file(*write, target); };
    }

    Sha256 hash;
    return stream_evidence(stream, hash, checkpoint);
}

FileEvidence stream_file(const fs::path &source, const fs::path &target,
                         const std::function<void()> &checkpoint)
{
    const File read(source, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    return stream_open_file(read, source, target, checkpoint);
}

std::array<std::uint32_t, 3> file_identity(const File &file, const fs::path &path)
{
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file.get(), &info))
    {
        windows_error("Cannot identify artifact file", path);
    }

    return {info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow};
}
#endif

struct LessPath
{
    bool operator()(const fs::path &left, const fs::path &right) const
    {
#ifdef _WIN32
        return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_LESS_THAN;
#else
        return left < right;
#endif
    }
};

void validate_inventory_paths(const FileInventory &files)
{
    if (files.empty())
    {
        throw std::invalid_argument("Artifact manifest has no files");
    }

    // Remember the original spelling of directory prefixes as well as files.
    std::map<fs::path, bool, LessPath> entries;
    for (const auto &[name, evidence] : files)
    {
        if (evidence.sha256.size() != sha256_bytes * 2 ||
            evidence.sha256.find_first_not_of(lower_hex) != std::string::npos)
        {
            throw std::invalid_argument("Invalid staged SHA-256 evidence: " + name);
        }

        fs::path prefix;
        std::string_view rest = name;
        for (;;)
        {
            const auto slash = rest.find('/');
            const auto component = rest.substr(0, slash);
            validate_path_component(component);
            prefix /= from_utf8(component);
            const bool file = slash == std::string_view::npos;
            const auto [entry, fresh] = entries.emplace(prefix, file);
            if (!fresh && (file || entry->second || entry->first.native() != prefix.native()))
            {
                throw std::invalid_argument("Colliding artifact manifest paths: " + name);
            }

            if (file)
            {
                break;
            }

            rest.remove_prefix(slash + 1);
        }
    }
}

#ifdef _WIN32

std::uint64_t file_position(const File &file, const fs::path &path, DWORD origin = FILE_CURRENT,
                            std::uint64_t offset = 0)
{
    LARGE_INTEGER result{};
    if (offset > static_cast<std::uint64_t>(std::numeric_limits<LONGLONG>::max()) ||
        !SetFilePointerEx(file.get(), LARGE_INTEGER{.QuadPart = static_cast<LONGLONG>(offset)}, &result,
                          origin))
    {
        windows_error("Cannot seek ZIP file", path);
    }

    return static_cast<std::uint64_t>(result.QuadPart);
}

DWORD read_zip_bytes(const File &file, const fs::path &path, std::span<unsigned char> bytes)
{
    DWORD count = 0;
    if (!ReadFile(file.get(), bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr))
    {
        windows_error("Cannot read ZIP data", path);
    }

    return count;
}

void read_exact(const File &file, const fs::path &path, std::span<unsigned char> bytes)
{
    if (read_zip_bytes(file, path, bytes) != bytes.size())
    {
        throw std::runtime_error("Truncated ZIP data or staged input: " + utf8(path));
    }
}

void require_eof(const File &file, const fs::path &path)
{
    std::array<unsigned char, 1> extra{};
    if (read_zip_bytes(file, path, extra) != 0)
    {
        throw std::runtime_error("Unexpected trailing ZIP data or staged input: " + utf8(path));
    }
}

void check_zip_name_lengths(const FileInventory &inventory)
{
    for (const auto &[name, evidence] : inventory)
    {
        if (name.size() > zip16_limit)
        {
            throw std::invalid_argument("Artifact path exceeds the ZIP filename limit: " + name);
        }
    }
}

void check_zip_stage(const fs::path &root, const FileInventory &inventory, DirectoryPins *pins,
                     const std::function<void()> &checkpoint)
{
    size_t observed = 0;
    for (const auto &entry : fs::recursive_directory_iterator(root))
    {
        if (checkpoint)
        {
            checkpoint();
        }

        if (inspect_path(entry.path()) == PathKind::Directory)
        {
            if (pins)
            {
                pins->pin(entry.path());
            }

            continue;
        }

        const auto name = utf8(entry.path().lexically_relative(root));
        if (!inventory.contains(name))
        {
            throw std::runtime_error("Unexpected staged artifact file: " + name);
        }

        ++observed;
    }

    if (observed != inventory.size())
    {
        throw std::runtime_error("Missing staged artifact files");
    }
}

class OpenZipInput : public ZipInput
{
  public:
    OpenZipInput(const File &file, fs::path path) : file(file), path(std::move(path))
    {
    }

    void read(std::span<unsigned char> bytes) override
    {
        read_exact(file, path, bytes);
    }

    void require_end() override
    {
        require_eof(file, path);
    }

    std::string label() const override
    {
        return utf8(path);
    }

  private:
    const File &file;
    fs::path path;
};

class StagedZipInput final : public ZipInput
{
  public:
    explicit StagedZipInput(const fs::path &path)
        : file(path, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING), input(file, path)
    {
    }

    void read(std::span<unsigned char> bytes) override
    {
        input.read(bytes);
    }

    void require_end() override
    {
        input.require_end();
    }

    std::string label() const override
    {
        return input.label();
    }

  private:
    File file;
    OpenZipInput input;
};

class OpenZipOutput final : public ZipOutput
{
  public:
    OpenZipOutput(const File &file, const fs::path &path) : file(file), path(path)
    {
    }

    std::uint64_t position() override
    {
        return file_position(file, path);
    }

    void seek(std::uint64_t offset) override
    {
        file_position(file, path, FILE_BEGIN, offset);
    }

    void write(std::span<const unsigned char> bytes) override
    {
        write_bytes(file, bytes.data(), static_cast<std::uint32_t>(bytes.size()), path);
    }

    void flush() override
    {
        flush_file(file, path);
    }

  private:
    const File &file;
    const fs::path &path;
};

class NativeZipSources final : public ZipSources
{
  public:
    explicit NativeZipSources(fs::path stage = {}) : stage(std::move(stage))
    {
    }

    std::unique_ptr<FileHash> open_hash() const override
    {
        return std::make_unique<Sha256>();
    }

    std::unique_ptr<ZipInput> open(std::string_view name) const override
    {
        return std::make_unique<StagedZipInput>(stage / from_utf8(name));
    }

  private:
    fs::path stage;
};

FileEvidence read_zip(const File &input, const fs::path &path, const FileInventory &inventory,
                      const std::function<void()> &checkpoint)
{
    OpenZipInput source(input, path);
    return verify_archive_bytes(source, NativeZipSources{}, inventory, checkpoint);
}

fs::path zip_temporary_path(const fs::path &directory)
{
    std::array<unsigned char, 16> token{};
    if (BCryptGenRandom(nullptr, token.data(), static_cast<ULONG>(token.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
    {
        throw std::runtime_error("Cannot reserve a private ZIP filename");
    }

    std::string name = ".archive-";
    for (const auto byte : token)
    {
        name += lower_hex[byte >> 4];
        name += lower_hex[byte & 15];
    }

    return directory / (name + ".tmp");
}

class PrivateZip
{
  public:
    explicit PrivateZip(const fs::path &directory)
        : path(zip_temporary_path(directory)), file(path, GENERIC_WRITE | DELETE, FILE_SHARE_READ, CREATE_NEW)
    {
    }

    ~PrivateZip()
    {
        if (!committed)
        {
            FILE_DISPOSITION_INFO remove{TRUE};
            SetFileInformationByHandle(file.get(), FileDispositionInfo, &remove, sizeof(remove));
        }
    }

    void commit(const fs::path &destination)
    {
        const auto target = platform::native_path_for_io(destination).native();
        const auto bytes = target.size() * sizeof(wchar_t);
        std::vector<unsigned char> storage(sizeof(FILE_RENAME_INFO) + bytes);
        auto *rename = reinterpret_cast<FILE_RENAME_INFO *>(storage.data());
        rename->ReplaceIfExists = FALSE;
        rename->RootDirectory = nullptr;
        rename->FileNameLength = static_cast<DWORD>(bytes);
        std::memcpy(rename->FileName, target.data(), bytes);

        if (!SetFileInformationByHandle(file.get(), FileRenameInfo, rename,
                                        static_cast<DWORD>(storage.size())))
        {
            windows_error("Cannot commit ZIP export without replacement", destination);
        }

        committed = true;
    }

    const fs::path path;
    const File file;

  private:
    bool committed = false;
};

void verify_tree(const fs::path &from, const fs::path &to, const FileInventory &files,
                 const std::function<void()> &checkpoint)
{
    check_directories(from, true);
    size_t observed = 0;
    for (const auto &entry : fs::recursive_directory_iterator(from))
    {
        if (inspect_path(entry.path()) == PathKind::Directory)
        {
            continue;
        }

        auto relative = entry.path().lexically_relative(from);
        const auto expected = files.find(utf8(relative));
        if (expected == files.end())
        {
            throw std::runtime_error("Unexpected staged artifact file: " + utf8(relative));
        }

        fs::path copy;
        if (!to.empty())
        {
            copy = to / relative;
            fs::create_directories(copy.parent_path());
        }

        if (stream_file(entry.path(), copy, checkpoint) != expected->second)
        {
            throw std::runtime_error("Artifact size or digest mismatch: " + utf8(relative));
        }

        ++observed;
    }

    if (observed != files.size())
    {
        throw std::runtime_error("Missing staged artifact files");
    }
}

bool try_lock(const File &file)
{
    OVERLAPPED offset{};
    if (LockFileEx(file.get(), LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &offset))
    {
        return true;
    }

    const auto error = GetLastError();
    if (error != ERROR_LOCK_VIOLATION)
    {
        throw std::system_error(static_cast<int>(error), std::system_category(),
                                "Artifact store locking failed");
    }

    return false;
}

void require_exclusion(const fs::path &path)
{
    constexpr auto sharing = FILE_SHARE_READ | FILE_SHARE_WRITE;
    const File contender(path, GENERIC_READ | GENERIC_WRITE, sharing, OPEN_EXISTING);
    // The caller already holds the lock through a distinct open file handle.
    if (try_lock(contender))
    {
        throw std::runtime_error("Destination does not enforce exclusive artifact locks");
    }
}

class StoreLock
{
  public:
    StoreLock(const fs::path &path, const std::function<void()> &checkpoint)
        : file(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, OPEN_ALWAYS)
    {
        const auto deadline = platform::MonotonicClock::now() + lock_timeout;
        while (!try_lock(file))
        {
            if (checkpoint)
            {
                checkpoint();
            }

            if (platform::MonotonicClock::now() >= deadline)
            {
                throw std::runtime_error("Timed out waiting for the artifact store lock");
            }

            std::this_thread::sleep_for(lock_poll_interval);
        }

        require_exclusion(path);
    }

  private:
    const File file;
};

void rename_exclusive(const fs::path &from, const fs::path &to)
{
    if (const auto error =
            platform::move_file(platform::native_path_for_io(from), platform::native_path_for_io(to), false))
    {
        throw fs::filesystem_error("Exclusive atomic artifact rename failed", to, error);
    }
}

void remove_orphan(const fs::path &path)
{
    const auto kind = inspect_path(path);
    if (kind == PathKind::Missing)
    {
        return;
    }

    if (kind != PathKind::Directory)
    {
        throw std::runtime_error("Unexpected entry in private staging: " + utf8(path));
    }

    for (const auto &entry : fs::recursive_directory_iterator(path))
    {
        inspect_path(entry.path());
    }

    fs::remove_all(path);
}

void recover_staging(const fs::path &staging)
{
    const auto marker = staging / staging_marker;
    if (inspect_path(marker) == PathKind::Missing)
    {
        if (!fs::is_empty(staging))
        {
            throw std::runtime_error("Unowned private artifact staging: " + utf8(staging));
        }

        const File owner(marker, GENERIC_WRITE, 0, CREATE_NEW);
        flush_file(owner, marker);
        return;
    }

    if (stream_file(marker, {}, {}).bytes != 0)
    {
        throw std::runtime_error("Conflicting private artifact staging marker: " + utf8(marker));
    }

    // The store lock is the lease for every in-flight staging directory. A
    // later holder can clean abandoned work even if the next cook changed keys.
    std::vector<fs::path> orphans;
    for (const auto &entry : fs::directory_iterator(staging))
    {
        if (entry.path() == marker)
        {
            continue;
        }

        const auto name = utf8(entry.path().filename());
        if (name.size() != sha256_bytes * 2 || name.find_first_not_of(lower_hex) != std::string::npos ||
            inspect_path(entry.path()) != PathKind::Directory)
        {
            throw std::runtime_error("Conflicting entry in private artifact staging: " + utf8(entry.path()));
        }

        orphans.push_back(entry.path());
    }

    for (const auto &path : orphans)
    {
        remove_orphan(path);
    }
}

void probe_rename(const fs::path &workspace)
{
    const auto from = workspace / "a";
    const auto to = workspace / "b";
    fs::create_directory(from);
    fs::create_directory(to);
    const auto collision =
        platform::move_file(platform::native_path_for_io(from), platform::native_path_for_io(to), false);
    if (!collision)
    {
        throw std::runtime_error("Destination overwrote an existing directory during the commit probe");
    }

    const auto error = static_cast<unsigned long>(collision.value());
    if ((error != ERROR_ALREADY_EXISTS && error != ERROR_FILE_EXISTS && error != ERROR_ACCESS_DENIED) ||
        !fs::remove(to))
    {
        windows_error("Artifact commit collision probe failed", to, error);
    }

    rename_exclusive(from, to);
    if (inspect_path(from) != PathKind::Missing || inspect_path(to) != PathKind::Directory)
    {
        throw std::runtime_error("Destination did not expose the expected atomic rename");
    }

    fs::remove(to);
}

constexpr std::string_view builds_directory = "builds";
constexpr std::string_view latest_filename = "latest.json";
constexpr size_t latest_digest_length = sha256_bytes * 2;
constexpr size_t latest_record_limit = 256;

void write_document(const fs::path &path, std::string_view text)
{
    const File file(path, GENERIC_WRITE, 0, CREATE_NEW);
    write_bytes(file, text.data(), static_cast<DWORD>(text.size()), path);
    flush_file(file, path);
}

std::string read_document(const fs::path &path, size_t limit)
{
    const File file(path, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    std::string text(limit + 1, '\0');
    DWORD count = 0;
    if (!ReadFile(file.get(), text.data(), static_cast<DWORD>(text.size()), &count, nullptr) || count > limit)
    {
        throw std::runtime_error("Cannot read artifact document: " + utf8(path));
    }

    text.resize(count);
    return text;
}

void rename_replace(const fs::path &from, const fs::path &to)
{
    if (const auto error =
            platform::move_file(platform::native_path_for_io(from), platform::native_path_for_io(to), true))
    {
        throw fs::filesystem_error("Atomic latest update failed", to, error);
    }
}

void probe_replace(const fs::path &work)
{
    const auto from = work / "replace-from";
    const auto to = work / "replace-to";
    write_document(from, "new");
    write_document(to, "old");
    rename_replace(from, to);
    if (inspect_path(from) != PathKind::Missing || read_document(to, 3) != "new")
    {
        throw std::runtime_error("Destination did not expose the expected latest replacement");
    }

    fs::remove(to);
}

std::string latest_record(std::string_view key)
{
    return "{\"schema\":1,\"key\":" + json_string(key) + ",\"receipt\":" +
           json_string(std::string(builds_directory) + '/' + std::string(key) + '/' +
                       std::string(receipt_filename)) +
           "}\n";
}

std::string read_latest(const fs::path &root)
{
    const auto path = root / latest_filename;
    if (inspect_path(path) == PathKind::Missing)
    {
        return {};
    }

    constexpr std::string_view prefix = "{\"schema\":1,\"key\":\"";
    const auto text = read_document(path, latest_record_limit);
    const auto key =
        std::string_view(text).substr(std::min(prefix.size(), text.size()), latest_digest_length);
    if (!is_digest(key) || latest_record(key) != text)
    {
        throw std::runtime_error("Conflicting artifact latest pointer");
    }

    const auto build = root / builds_directory / key;
    check_directories(build, true);
    const File receipt(build / receipt_filename, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    return text;
}

void advance_latest(const fs::path &work, const fs::path &root, const std::string &key)
{
    const auto pending = work / latest_filename;
    const auto latest = root / latest_filename;
    const auto text = latest_record(key);
    write_document(pending, text);
    try
    {
        rename_replace(pending, latest);
    }
    catch (const fs::filesystem_error &)
    {
        // A lost SMB response can follow a successful server-side rename.
        if (read_latest(root) != text)
        {
            throw;
        }
    }
}

std::optional<std::string> verify_archive_drop(const fs::path &directory, const fs::path &archive_name,
                                               const FileEvidence &expected,
                                               const ArchiveDropReceipt &evidence,
                                               const std::function<void()> &checkpoint)
{
    const auto receipt = directory / receipt_filename;
    const auto manifest_path = directory / archive_manifest_filename;
    const auto zip = directory / archive_name;
    const ArchiveReplayReadback readback{
        [&](size_t limit) { return read_document(receipt, limit); },
        [&](const auto &visit) {
            for (const auto &entry : fs::directory_iterator(directory))
            {
                visit(entry.path());
            }
        },
        [&](size_t limit) { return read_document(manifest_path, limit); },
        [&] { return stream_file(zip, {}, checkpoint); },
    };
    return verify_archive_replay(evidence, expected, readback, archive_name, directory);
}

class ArchiveScratch
{
  public:
    explicit ArchiveScratch(fs::path path) : path(std::move(path))
    {
        if (!fs::create_directory(this->path))
        {
            throw std::runtime_error("Could not claim private archive staging: " + utf8(this->path));
        }
    }

    ~ArchiveScratch()
    {
        try
        {
            remove_orphan(path);
        }
        catch (const std::exception &)
        {
            // The next lock holder reclaims the marked staging.
        }
    }

    ArchiveScratch(const ArchiveScratch &) = delete;
    ArchiveScratch &operator=(const ArchiveScratch &) = delete;

    const fs::path path;
};

void verify_receipt(const fs::path &directory, const std::string &expected, const FileInventory &inventory,
                    const std::function<void()> &checkpoint)
{
    const auto path = directory / receipt_filename;
    const File file(path, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    std::string actual(expected.size() + 1, '\0');
    DWORD count = 0;
    if (!ReadFile(file.get(), actual.data(), static_cast<DWORD>(actual.size()), &count, nullptr) ||
        count != expected.size() || std::string_view(actual).substr(0, count) != expected)
    {
        throw std::runtime_error("Conflicting committed artifact receipt: " + utf8(directory));
    }

    const auto files = directory / payload_directory;
    for (const auto &entry : fs::directory_iterator(directory))
    {
        if (entry.path() != path && entry.path() != files)
        {
            throw std::runtime_error("Unexpected entry in committed artifact drop: " + utf8(entry.path()));
        }
    }

    verify_tree(files, {}, inventory, checkpoint);
}
#endif
} // namespace

bool is_digest(std::string_view text)
{
    return text.size() == sha256_bytes * 2 && text.find_first_not_of(lower_hex) == std::string_view::npos;
}

void require_artifact_host(const char *message)
{
#ifdef _WIN32
    (void)message;
#else
    throw std::runtime_error(message);
#endif
}

std::string hash_artifact_text(std::string_view contents, const char *unavailable)
{
#ifdef _WIN32
    (void)unavailable;
    return sha256(contents);
#else
    (void)contents;
    throw std::runtime_error(unavailable);
#endif
}

void validate_inventory(const FileInventory &inventory)
{
    validate_inventory_paths(inventory);
}

void verify_archive_stage(const VerifiedProduct &product, const std::function<void()> &checkpoint)
{
#ifdef _WIN32
    verify_tree(fs::absolute(product.stage()), {}, product.manifest().files, checkpoint);
#else
    (void)product;
    (void)checkpoint;
#endif
}

bool contains_path(const fs::path &root, const fs::path &candidate)
{
    auto position = candidate.begin();
    for (const auto &component : root)
    {
        if (position == candidate.end() || !same_component(component, *position++))
        {
            return false;
        }
    }

    return true;
}

bool contains_physical_path(const fs::path &root, const fs::path &candidate)
{
    if (contains_path(root, candidate))
    {
        return true;
    }

    // Compare existing ancestors as filesystem objects. Drive letters, UNC spellings
    // and Windows short names may refer to a directory with a different lexical path.
    for (auto current = candidate; !current.empty(); current = current.parent_path())
    {
        std::error_code ignored;
        if (fs::equivalent(root, current, ignored))
        {
            return true;
        }

        if (current == current.root_path() || is_share_root(current))
        {
            break;
        }
    }

    return false;
}

fs::path authorize_destination(const fs::path &base, const fs::path &root, std::string_view configured)
{
    if (configured.empty() || configured.find('\\') != std::string_view::npos ||
        configured.starts_with("//?/") || configured.starts_with("//./"))
    {
        throw std::invalid_argument("Use a plain artifact directory path with forward slashes");
    }

    const auto path = from_utf8(configured);
    if (path.has_root_path() && !path.is_absolute())
    {
        throw std::invalid_argument(
            "Artifact destination must be relative to the definition or fully absolute");
    }

    for (const auto &component : path.relative_path())
    {
        validate_path_component(utf8(component));
    }

    const auto destination = (base / path).make_preferred();
    const auto anchor = root.lexically_normal().make_preferred();
    if (!contains_path(anchor, destination))
    {
        throw std::invalid_argument("Artifact destination is outside the allowed root: " + utf8(destination));
    }

    return destination;
}

fs::path resolve_destination(const fs::path &base, const fs::path &root, std::string_view configured)
{
    const auto destination = authorize_destination(base, root, configured);
    const auto anchor = root.lexically_normal().make_preferred();
    check_directories(anchor, true);
    check_directories(destination, false);
    auto resolved = fs::weakly_canonical(destination).make_preferred();
    const auto canonical_anchor = fs::canonical(anchor).make_preferred();
    if (std::ranges::mismatch(canonical_anchor, resolved).in1 != canonical_anchor.end())
    {
        throw std::invalid_argument("Resolved artifact destination is outside the allowed root: " +
                                    utf8(resolved));
    }

    return resolved;
}

#ifdef _WIN32
std::string sha256(std::string_view contents)
{
    if (contents.size() > std::numeric_limits<ULONG>::max())
    {
        throw std::invalid_argument("SHA-256 input exceeds the supported size");
    }

    Sha256 hash;
    hash.add({reinterpret_cast<const unsigned char *>(contents.data()), contents.size()});
    return hash.finish();
}

FileEvidence copy_verified_file(const fs::path &source, const fs::path &target,
                                const std::function<void()> &checkpoint)
{
    return stream_file(source, target, checkpoint);
}
#endif

FileEvidence measure(const fs::path &file, const std::function<void()> &checkpoint)
{
#ifdef _WIN32
    return stream_file(fs::absolute(file), {}, checkpoint);
#else
    (void)file;
    (void)checkpoint;
    throw std::runtime_error("Verified package evidence is unavailable on this host");
#endif
}

FileEvidence verify_zip(const fs::path &path, const FileInventory &inventory,
                        const std::function<void()> &checkpoint)
{
#ifdef _WIN32
    validate_inventory_paths(inventory);
    check_zip_name_lengths(inventory);
    const auto absolute = fs::absolute(path).make_preferred();
    validate_path_component(utf8(absolute.filename()));
    const DirectoryPins pins(absolute.parent_path(), false);
    const File file(absolute, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    return read_zip(file, absolute, inventory, checkpoint);
#else
    (void)path;
    (void)inventory;
    (void)checkpoint;
    throw std::runtime_error("Verified ZIP export requires Windows");
#endif
}

ZipExport verify_zip_export(const fs::path &path, const Manifest &manifest, const FileEvidence &expected,
                            const std::function<void()> &checkpoint)
{
#ifdef _WIN32
    if (!std::holds_alternative<EditorBundle>(manifest.product) &&
        !std::holds_alternative<ToolBundle>(manifest.product))
    {
        throw std::invalid_argument("UGS ZIP resume requires an Editor or tool bundle");
    }

    const auto identity = content_identity(manifest);
    check_zip_name_lengths(manifest.files);
    const auto absolute = fs::absolute(path).make_preferred();
    validate_path_component(utf8(absolute.filename()));
    const DirectoryPins pins(absolute.parent_path(), false);
    const File file(absolute, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    if (read_zip(file, absolute, manifest.files, checkpoint) != expected)
    {
        throw std::runtime_error("Retained ZIP differs from the pinned producer receipt");
    }

    return ZipExport(absolute, expected, identity, std::nullopt, file_identity(file, absolute));
#else
    (void)path;
    (void)manifest;
    (void)expected;
    (void)checkpoint;
    throw std::runtime_error("Verified ZIP reuse requires Windows");
#endif
}

ZipExport export_zip(const VerifiedProduct &product, const fs::path &directory,
                     const std::function<void()> &checkpoint)
{
#ifdef _WIN32
    const auto &manifest = product.manifest();
    validate_manifest(manifest);
    product.verify_content_report(checkpoint);
    const auto &inventory = manifest.files;
    check_zip_name_lengths(inventory);
    const auto name =
        zip_filename(manifest.logical_name ? *manifest.logical_name
                                           : default_logical_name(manifest.product, manifest.origin));
    const auto stage_path = fs::absolute(product.stage()).make_preferred();
    const auto output_path = fs::absolute(directory).make_preferred();
    check_directories(stage_path, true);
    check_directories(output_path, false);
    DirectoryPins source_pins(stage_path, false);
    const auto stage = fs::canonical(stage_path);
    const auto output = fs::weakly_canonical(output_path);
    if (contains_path(stage, output) || contains_path(output, stage))
    {
        throw std::invalid_argument("ZIP export directory overlaps the verified artifact stage");
    }

    check_zip_stage(stage, inventory, &source_pins, checkpoint);
    const DirectoryPins output_pins(output_path);
    if (fs::canonical(output_path) != output)
    {
        throw std::invalid_argument("ZIP export directory changed during preparation");
    }

    const auto destination = output / from_utf8(name);
    if (inspect_path(destination) != PathKind::Missing)
    {
        throw std::runtime_error("ZIP export already exists: " + utf8(destination));
    }

    const auto content = identify_content(manifest);
    // Keep the incomplete file beside the export directory, on the same pinned volume.
    PrivateZip archive(output.parent_path());
    OpenZipOutput target(archive.file, archive.path);
    generate_zip(target, NativeZipSources(stage), inventory, checkpoint);
    const File reopened(archive.path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        OPEN_EXISTING);
    const auto evidence = read_zip(reopened, archive.path, inventory, checkpoint);
    check_zip_stage(stage, inventory, nullptr, checkpoint);
    if (checkpoint)
    {
        checkpoint();
    }

    ZipExport result{destination, evidence, content,
                     manifest.strict_game ? manifest.strict_game->content_policy : std::nullopt,
                     file_identity(archive.file, archive.path)};
    archive.commit(destination);
    return result;
#else
    (void)product;
    (void)directory;
    (void)checkpoint;
    throw std::runtime_error("Verified ZIP export requires Windows");
#endif
}

PublicationLocation DirectoryProvider::commit(const PublicationRequest &request,
                                              const VerifiedProduct &product,
                                              const std::function<void()> &checkpoint)
{
#ifdef _WIN32
    if (request.archive)
    {
        return commit_archive(request, product, checkpoint);
    }

    const auto &manifest = product.manifest();
    const auto &files = manifest.files;
    const auto [key, receipt] = raw_drop_receipt(request.store, manifest, false);
    const auto root = fs::absolute(destination);
    check_directories(root, false);
    DirectoryPins pins(root);
    const StoreLock lock(root / lock_filename, checkpoint);
    const auto staging = root / private_directory;
    check_directories(staging, false);
    fs::create_directory(staging);
    pins.pin(staging);
    const auto work = staging / key;
    const auto final = root / key;
    const auto location = [](const std::string &key, const fs::path &directory) {
        return PublicationLocation{key, utf8(directory / receipt_filename)};
    };
    const auto replay = [&](const std::string &committed_key,
                            const std::string &expected_receipt) -> std::optional<PublicationLocation> {
        const auto directory = root / committed_key;
        const auto kind = inspect_path(directory);
        if (kind == PathKind::Missing)
        {
            return std::nullopt;
        }

        if (kind != PathKind::Directory)
        {
            throw std::runtime_error("Conflicting artifact commit path: " + utf8(directory));
        }

        pins.pin(directory);
        verify_receipt(directory, expected_receipt, files, checkpoint);
        verify_tree(fs::absolute(product.stage()), {}, files, checkpoint);
        recover_staging(staging);
        return location(committed_key, directory);
    };
    if (auto committed = replay(key, receipt))
    {
        return std::move(*committed);
    }

    if (product.legacy_schema1 && !manifest.strict_game->content_policy)
    {
        const auto legacy = raw_drop_receipt(request.store, manifest, true);
        if (auto committed = replay(legacy.key, legacy.text))
        {
            return std::move(*committed);
        }
    }

    recover_staging(staging);
    if (!fs::create_directory(work))
    {
        throw std::runtime_error("Could not claim private artifact staging: " + utf8(work));
    }

    const auto data = work / payload_directory;
    try
    {
        probe_rename(work);
        fs::create_directory(data);
        verify_tree(fs::absolute(product.stage()), data, files, checkpoint);
        verify_tree(data, {}, files, checkpoint);
        const auto marker = work / receipt_filename;
        {
            const File file(marker, GENERIC_WRITE, 0, CREATE_NEW);
            write_bytes(file, receipt.data(), static_cast<DWORD>(receipt.size()), marker);
            flush_file(file, marker);
        }

        if (checkpoint)
        {
            checkpoint();
        }
    }
    catch (...)
    {
        // Preserve the original failure. A future owner can recover leftover staging.
        try
        {
            remove_orphan(work);
        }
        catch (const std::exception &)
        {
        }

        throw;
    }

    // A failed rename may have committed remotely. Leave staging alone and reconcile on retry.
    try
    {
        rename_exclusive(work, final);
    }
    catch (const fs::filesystem_error &)
    {
        if (inspect_path(final) != PathKind::Directory)
        {
            throw;
        }
    }

    pins.pin(final);
    verify_receipt(final, receipt, files, {});
    return location(key, final);
#else
    (void)destination;
    (void)request;
    (void)product;
    (void)checkpoint;
    throw std::runtime_error("Verified directory publication is unavailable on this host");
#endif
}
#ifdef _WIN32
PublicationLocation DirectoryProvider::commit_archive(const PublicationRequest &request,
                                                      const VerifiedProduct &product,
                                                      const std::function<void()> &checkpoint)
{
    const auto &manifest = product.manifest();
    const auto &options = request.archive.value();
    const bool moving = options.transfer == DirectoryTransfer::Move;
    const auto content = identify_content(manifest);
    if (!archive || archive->content != content ||
        archive->content_policy != manifest.strict_game->content_policy)
    {
        throw std::invalid_argument("Archive publication requires the verified ZIP for the package");
    }

    const auto name =
        zip_filename(request.logical_name ? *request.logical_name
                                          : default_logical_name(manifest.product, manifest.origin));
    const auto filename = from_utf8(name);
    if (archive->path.filename() != filename)
    {
        throw std::invalid_argument("Verified ZIP name does not match the planned archive publication");
    }

    const auto root = fs::absolute(destination).make_preferred();
    const auto stage = fs::absolute(product.stage()).make_preferred();
    const auto exports = archive->path.parent_path();
    for (const auto &source : {stage, exports})
    {
        if (contains_physical_path(root, source) || contains_physical_path(source, root))
        {
            throw std::invalid_argument("Artifact destination overlaps the verified stage or ZIP exports");
        }
    }

    // The original stage is neither transferred nor cleaned up by this provider.
    const DirectoryPins export_pins(exports, false);
    check_directories(root, false);
    DirectoryPins pins(root);
    const StoreLock lock(root / lock_filename, checkpoint);
    const auto builds = root / builds_directory;
    const auto staging = root / private_directory;
    check_directories(builds, false);
    check_directories(staging, false);
    fs::create_directory(builds);
    fs::create_directory(staging);
    pins.pin(builds);
    pins.pin(staging);
    recover_staging(staging);

    const auto receipt = archive_drop_receipt(request, manifest, *archive, name);
    const auto &[key, manifest_text, receipt_prefix] = receipt;
    if (manifest_text.size() >= std::numeric_limits<DWORD>::max() ||
        receipt_prefix.size() > latest_record_limit * 4)
    {
        throw std::invalid_argument("Archive publication evidence exceeds the supported size");
    }

    const auto final = builds / key;
    const bool replay = inspect_path(final) != PathKind::Missing;
    std::optional<File> source;
    if (!replay || !moving || inspect_path(archive->path) != PathKind::Missing)
    {
        // Hold a single source handle across verification and optional cleanup.
        source.emplace(archive->path, GENERIC_READ | (moving ? DELETE : DWORD{0}), FILE_SHARE_READ,
                       OPEN_EXISTING);
        if (file_identity(*source, archive->path) != archive->file_identity)
        {
            throw std::runtime_error("The original disposable ZIP was replaced: " + utf8(archive->path));
        }
    }

    const auto verify = [&](const fs::path &directory) {
        return verify_archive_drop(directory, filename, archive->archive, receipt, checkpoint);
    };
    std::optional<ArchiveScratch> work;
    if (!replay)
    {
        const auto predecessor = options.latest ? json_string(sha256(read_latest(root))) : "null";
        work.emplace(staging / key);
        probe_rename(work->path);
        if (options.latest)
        {
            probe_replace(work->path);
        }

        const auto drop = work->path / "drop";
        fs::create_directory(drop);
        if (stream_open_file(*source, archive->path, drop / filename, checkpoint) != archive->archive)
        {
            throw std::runtime_error("Verified ZIP changed before publication");
        }

        write_document(drop / archive_manifest_filename, manifest_text);
        write_document(drop / receipt_filename, receipt.serialize(predecessor));
        verify(drop);
        if (checkpoint)
        {
            checkpoint();
        }

        try
        {
            rename_exclusive(drop, final);
        }
        catch (const fs::filesystem_error &)
        {
            if (inspect_path(final) != PathKind::Directory)
            {
                throw;
            }
        }
    }
    else if (source && stream_open_file(*source, archive->path, {}, checkpoint) != archive->archive)
    {
        throw std::runtime_error("Verified ZIP changed before replay");
    }

    pins.pin(final);
    const auto predecessor = verify(final);
    PublicationLocation location{key, utf8(final / receipt_filename)};
    if (options.latest && predecessor && *predecessor == sha256(read_latest(root)))
    {
        if (!work)
        {
            work.emplace(staging / key);
            probe_replace(work->path);
        }

        if (checkpoint)
        {
            checkpoint();
        }

        advance_latest(work->path, root, key);
    }
    else if (checkpoint)
    {
        checkpoint();
    }

    // The archive and any requested pointer update are committed. Report cleanup
    // failure separately so callers can reconcile it without reclassifying the drop.
    if (moving && source)
    {
        FILE_DISPOSITION_INFO disposition{TRUE};
        location.export_cleanup_pending = !SetFileInformationByHandle(source->get(), FileDispositionInfo,
                                                                      &disposition, sizeof(disposition));
    }

    return location;
}
#endif

#ifdef _WIN32
namespace
{
constexpr auto http_call_timeout_ms = 15000;
constexpr auto http_attempt_timeout = std::chrono::minutes(30);
constexpr int http_retry_limit = 3;
constexpr size_t http_buffer_size = 192 * 1024; // Divisible by three for streaming base64.
constexpr size_t http_metadata_limit = 256 * 1024;

std::wstring ascii_wide(std::string_view value)
{
    return {value.begin(), value.end()};
}

class HttpHandle
{
  public:
    explicit HttpHandle(HINTERNET value) : handle(value)
    {
        if (!handle)
        {
            throw std::runtime_error("Cannot initialize HTTP publication");
        }
    }

    ~HttpHandle()
    {
        WinHttpCloseHandle(handle);
    }

    HttpHandle(const HttpHandle &) = delete;
    HttpHandle &operator=(const HttpHandle &) = delete;

    HINTERNET get() const
    {
        return handle;
    }

  private:
    HINTERNET handle;
};

enum class HttpOutcome
{
    Confirmed,
    Transient,
    Rejected,
    InvalidConfirmation,
};

HttpOutcome transport_error()
{
    switch (GetLastError())
    {
    case ERROR_WINHTTP_TIMEOUT:
    case ERROR_WINHTTP_CONNECTION_ERROR:
    case ERROR_WINHTTP_CANNOT_CONNECT:
    case ERROR_WINHTTP_NAME_NOT_RESOLVED:
    case ERROR_WINHTTP_RESEND_REQUEST:
    case ERROR_WINHTTP_INVALID_SERVER_RESPONSE:
    case ERROR_NETNAME_DELETED:
    case ERROR_CONNECTION_ABORTED:
        return HttpOutcome::Transient;
    default:
        return HttpOutcome::Rejected;
    }
}

void add_header(const HttpHandle &request, const std::wstring &line)
{
    if (!WinHttpAddRequestHeaders(request.get(), line.c_str(), static_cast<DWORD>(line.size()),
                                  WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE))
    {
        throw std::runtime_error("Cannot set HTTP publication headers");
    }
}

bool confirmed_header(const HttpHandle &request, std::string_view name, std::string_view expected)
{
    std::array<wchar_t, 128> value{};
    auto size = static_cast<DWORD>(sizeof(value));
    DWORD index = 0;
    const auto header = ascii_wide(name);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_CUSTOM, header.c_str(), value.data(), &size,
                             &index) ||
        std::wstring_view(value.data()) != ascii_wide(expected))
    {
        return false;
    }

    size = static_cast<DWORD>(sizeof(value));
    return !WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_CUSTOM, header.c_str(), value.data(), &size,
                                &index) &&
           GetLastError() == ERROR_WINHTTP_HEADER_NOT_FOUND;
}

struct HttpWireBody
{
    std::string type;
    std::string prefix{};
    std::string suffix{};
    std::string disposition{};
    bool base64 = false;

    std::uint64_t size(std::uint64_t bytes) const
    {
        return prefix.size() + (base64 ? ((bytes + 2) / 3) * 4 : bytes) + suffix.size();
    }
};

std::string attachment_header(std::string_view filename)
{
    constexpr std::string_view upper_hex = "0123456789ABCDEF";
    std::string result = "Content-Disposition: attachment; filename*=UTF-8''";
    for (const unsigned char byte : filename)
    {
        if (http_name_characters.find(static_cast<char>(byte)) != std::string_view::npos || byte == '.')
        {
            result += static_cast<char>(byte);
        }
        else
        {
            result += '%';
            result += upper_hex[byte >> 4];
            result += upper_hex[byte & 15];
        }
    }

    return result;
}

HttpWireBody make_http_body(const HttpPublication &settings, std::string_view filename, std::string_view key)
{
    const auto &options = settings.options;
    if (options.file_field.empty())
    {
        return {"application/zip", {}, {}, attachment_header(filename)};
    }

    if (options.json)
    {
        auto start = settings.metadata.substr(0, settings.metadata.size() - 1);
        if (start.size() > 1)
        {
            start += ',';
        }

        return {"application/json", start + json_string(options.file_field) + ":\"", "\"}",
                attachment_header(filename), true};
    }

    const auto boundary = "darkhephy-" + std::string(key.substr(0, 48));
    const auto part = "--" + boundary + "\r\nContent-Disposition: form-data; name=\"";
    return {"multipart/form-data; boundary=" + boundary,
            part + options.metadata_field + "\"\r\nContent-Type: application/json\r\n\r\n" +
                settings.metadata + "\r\n" + part + options.file_field + "\"; filename=\"" +
                std::string(filename) + "\"\r\nContent-Type: application/zip\r\n\r\n",
            "\r\n--" + boundary + "--\r\n"};
}

std::string base64_chunk(std::span<const unsigned char> bytes)
{
    constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string result;
    result.reserve(((bytes.size() + 2) / 3) * 4);
    for (size_t i = 0; i < bytes.size(); i += 3)
    {
        const bool second = i + 1 < bytes.size();
        const bool third = i + 2 < bytes.size();
        const unsigned data = (static_cast<unsigned>(bytes[i]) << 16) |
                              (second ? static_cast<unsigned>(bytes[i + 1]) << 8 : 0U) |
                              (third ? bytes[i + 2] : 0U);
        result += alphabet[(data >> 18) & 63];
        result += alphabet[(data >> 12) & 63];
        result += second ? alphabet[(data >> 6) & 63] : '=';
        result += third ? alphabet[data & 63] : '=';
    }

    return result;
}

constexpr std::string_view report_digest_header = "x-darkhephy-content-report-sha256";

HttpOutcome send_http(const HttpPublication &settings, const File &source, const FileEvidence &evidence,
                      const std::optional<ContentQualification> &content_policy, const HttpWireBody &body,
                      const std::string &key, std::wstring_view token,
                      const std::function<void()> &checkpoint, const std::function<void()> &mark_pending)
{
    const auto &options = settings.options;
    const auto url = ascii_wide(options.endpoint);
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = static_cast<DWORD>(-1);
    parts.dwUrlPathLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &parts) || !parts.lpszHostName ||
        !parts.lpszUrlPath)
    {
        throw std::invalid_argument("Invalid HTTP publication endpoint");
    }

    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    const std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
    const HttpHandle session(WinHttpOpen(L"DarkHephy", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME,
                                         WINHTTP_NO_PROXY_BYPASS, 0));
    if (!WinHttpSetTimeouts(session.get(), http_call_timeout_ms, http_call_timeout_ms, http_call_timeout_ms,
                            http_call_timeout_ms))
    {
        throw std::runtime_error("Cannot configure HTTP publication timeouts");
    }

    const HttpHandle connection(WinHttpConnect(session.get(), host.c_str(), parts.nPort, 0));
    const HttpHandle request(
        WinHttpOpenRequest(connection.get(), options.method == HttpMethod::Post ? L"POST" : L"PUT",
                           path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                           parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0));
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION |
                     WINHTTP_DISABLE_KEEP_ALIVE;
    if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)))
    {
        throw std::runtime_error("Cannot configure HTTP publication safeguards");
    }

    const auto length = body.size(evidence.bytes);
    add_header(request, L"Content-Length: " + std::to_wstring(length));
    add_header(request, L"Content-Type: " + ascii_wide(body.type));
    if (!body.disposition.empty())
    {
        add_header(request, ascii_wide(body.disposition));
    }

    for (const auto &[name, value] : options.headers)
    {
        add_header(request, ascii_wide(name + ": " + value));
    }

    if (content_policy)
    {
        add_header(request,
                   ascii_wide(std::string(report_digest_header) + ": " + content_policy->report_sha256));
    }

    if (settings.idempotency)
    {
        add_header(request, L"Idempotency-Key: " + ascii_wide(key));
    }

    if (!token.empty())
    {
        constexpr std::wstring_view prefix = L"Authorization: Bearer ";
        constexpr std::wstring_view alphabet =
            L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~+/=";
        std::array<wchar_t, 1100> header{};
        if (token.size() >= header.size() - prefix.size() ||
            token.find_first_not_of(alphabet) != std::wstring_view::npos)
        {
            throw std::runtime_error("Invalid HTTP bearer credential");
        }

        std::copy(prefix.begin(), prefix.end(), header.begin());
        std::copy(token.begin(), token.end(), header.begin() + prefix.size());
        const bool added = WinHttpAddRequestHeaders(request.get(), header.data(),
                                                    static_cast<DWORD>(prefix.size() + token.size()),
                                                    WINHTTP_ADDREQ_FLAG_ADD);
        SecureZeroMemory(header.data(), sizeof(header));
        if (!added)
        {
            throw std::runtime_error("Cannot set HTTP authorization");
        }
    }

    const auto deadline = platform::MonotonicClock::now() + http_attempt_timeout;
    const auto check = [&] {
        if (checkpoint)
        {
            checkpoint();
        }

        if (platform::MonotonicClock::now() >= deadline)
        {
            throw std::runtime_error("HTTP publication timed out; remote outcome is unconfirmed");
        }
    };

    const auto write = [&](std::string_view data) {
        check();
        if (data.empty())
        {
            return true;
        }

        DWORD count = 0;
        return WinHttpWriteData(request.get(), data.data(), static_cast<DWORD>(data.size()), &count) &&
               count == data.size();
    };
    LARGE_INTEGER start{};
    if (!SetFilePointerEx(source.get(), start, nullptr, FILE_BEGIN))
    {
        throw std::runtime_error("Cannot rewind verified HTTP archive");
    }

    auto buffer = std::vector<unsigned char>(http_buffer_size);
    Sha256 hash;
    check();
    mark_pending();
    const auto total = length >= std::numeric_limits<DWORD>::max() ? WINHTTP_IGNORE_REQUEST_TOTAL_LENGTH
                                                                   : static_cast<DWORD>(length);
    if (!WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0,
                            total, 0) ||
        !write(body.prefix))
    {
        return transport_error();
    }

    auto remaining = evidence.bytes;
    while (remaining)
    {
        check();
        const auto expected = static_cast<DWORD>(std::min<std::uint64_t>(remaining, buffer.size()));
        DWORD read = 0;
        if (!ReadFile(source.get(), buffer.data(), expected, &read, nullptr) || read != expected)
        {
            throw std::runtime_error("Verified HTTP archive became unreadable");
        }

        const auto bytes = std::span(buffer).first(read);
        hash.add(bytes);
        if (body.base64 ? !write(base64_chunk(bytes))
                        : !write({reinterpret_cast<const char *>(bytes.data()), bytes.size()}))
        {
            return transport_error();
        }

        remaining -= read;
    }

    if (hash.finish() != evidence.sha256)
    {
        throw std::runtime_error("HTTP upload source changed; remote outcome is unconfirmed");
    }

    if (!write(body.suffix) || !WinHttpReceiveResponse(request.get(), nullptr))
    {
        return transport_error();
    }

    check();
    DWORD status = 0;
    DWORD status_size = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX))
    {
        return HttpOutcome::InvalidConfirmation;
    }

    switch (status)
    {
    case 408:
    case 429:
    case 500:
    case 502:
    case 503:
    case 504:
        return HttpOutcome::Transient;
    default:
        break;
    }

    if (status < 200 || status >= 300 || status == 202 || status == 206)
    {
        return HttpOutcome::Rejected;
    }

    return confirmed_header(request, options.digest_header, evidence.sha256) &&
                   confirmed_header(request, options.size_header, std::to_string(evidence.bytes))
               ? HttpOutcome::Confirmed
               : HttpOutcome::InvalidConfirmation;
}
} // namespace
#endif

PublicationLocation HttpProvider::commit(const PublicationRequest &request, const VerifiedProduct &product,
                                         const std::function<void()> &checkpoint)
{
#ifdef _WIN32
    const auto &options = settings.options;
    if (!valid_http_endpoint(options.endpoint, allow_loopback_fixture) ||
        !valid_http_field(options.digest_header) || !valid_http_field(options.size_header) ||
        !valid_http_field(options.metadata_field) ||
        (!options.file_field.empty() && !valid_http_field(options.file_field)) || !request.archive ||
        settings.metadata.size() < 2 || settings.metadata.size() > http_metadata_limit ||
        settings.metadata.front() != '{' || settings.metadata.back() != '}')
    {
        throw std::invalid_argument("Invalid HTTP publication settings");
    }

    for (const auto &[name, value] : options.headers)
    {
        if (!valid_custom_header(name, value) || (archive.content_policy && name == report_digest_header))
        {
            throw std::invalid_argument("Invalid HTTP publication header");
        }
    }

    const auto &manifest = product.manifest();
    const auto content = content_identity(manifest);
    if (archive.content != content || archive.content_policy != manifest.strict_game->content_policy)
    {
        throw std::invalid_argument("HTTP publication requires the verified ZIP for the package");
    }

    const auto [key, filename, summary] =
        http_publication_receipt(request, manifest, archive, options, settings.metadata);
    const auto &evidence = archive.archive;
    const auto root = fs::absolute(settings.receipt_root).lexically_normal();
    if (GetDriveTypeW(root.root_path().c_str()) != DRIVE_FIXED)
    {
        throw std::invalid_argument("HTTP publication receiptRoot must use a fixed local drive");
    }

    const DirectoryPins receipt_pins(root, false);
    const StoreLock lock(root / (key + ".lock"), checkpoint);
    const auto pending = root / (key + ".pending");
    const auto blocked = root / (key + ".blocked");
    const auto receipt = root / (key + ".json");
    const auto confirming = root / (key + ".confirming");
    const auto verify_replay_source = [&] {
        if (archive.content_policy && measure(archive.path, checkpoint) != evidence)
        {
            throw std::runtime_error("HTTP publication source does not match the verified ZIP");
        }
    };
    const PublicationLocation location{key, path_utf8(receipt)};
    if (inspect_path(receipt) != PathKind::Missing)
    {
        require_receipt_match(read_document(receipt, summary.size()), summary,
                              "HTTP publication receipt conflicts with verified evidence");

        verify_replay_source();
        return location;
    }

    if (inspect_path(confirming) != PathKind::Missing)
    {
        require_receipt_match(read_document(confirming, summary.size()), summary,
                              "Incomplete HTTP receipt requires operator reconciliation");

        verify_replay_source();
        rename_exclusive(confirming, receipt);
        return location;
    }

    if (inspect_path(blocked) != PathKind::Missing)
    {
        throw std::runtime_error("HTTP publication requires operator reconciliation");
    }

    constexpr std::string_view replayable = "idempotency-key-v1\n";
    bool started = inspect_path(pending) != PathKind::Missing;
    if (started && (!settings.idempotency || read_document(pending, replayable.size()) != replayable))
    {
        throw std::runtime_error("HTTP publication has an unconfirmed outcome; reconcile before resending");
    }

    const DirectoryPins source_pins(archive.path.parent_path(), false);
    const File file(archive.path, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    if (stream_open_file(file, archive.path, {}, checkpoint) != evidence)
    {
        throw std::runtime_error("HTTP publication source does not match the verified ZIP");
    }

    const auto body = make_http_body(settings, filename, key);
    const auto mark_pending = [&] {
        if (!started)
        {
            write_document(pending, settings.idempotency ? replayable : "single-attempt\n");
            started = true;
        }
    };

    const auto transfer = [&](std::wstring_view token) {
        for (int attempt = 0; attempt < (settings.idempotency ? http_retry_limit : 1); ++attempt)
        {
            switch (send_http(settings, file, evidence, archive.content_policy, body, key, token, checkpoint,
                              mark_pending))
            {
            case HttpOutcome::Confirmed:
                write_document(confirming, summary);
                rename_exclusive(confirming, receipt);
                return;
            case HttpOutcome::Transient:
                if (settings.idempotency && attempt + 1 < http_retry_limit)
                {
                    const auto wait = std::chrono::milliseconds(250 * (1 << attempt));
                    std::this_thread::sleep_for(wait);
                }

                break;
            case HttpOutcome::Rejected:
                write_document(blocked, "rejected\n");
                throw std::runtime_error(
                    "HTTP publication rejected or conflicted; reconcile before resending");
            case HttpOutcome::InvalidConfirmation:
                write_document(blocked, "invalid-confirmation\n");
                throw std::runtime_error("HTTP response did not confirm the verified ZIP digest and size");
            }
        }

        throw std::runtime_error("HTTP publication transport failed; remote outcome is unconfirmed");
    };

    if (bearer)
    {
        bearer(transfer);
    }
    else
    {
        transfer({});
    }

    return location;
#else
    (void)request;
    (void)product;
    (void)checkpoint;
    throw std::runtime_error("HTTP artifact publication requires Windows");
#endif
}

} // namespace dh::artifacts
