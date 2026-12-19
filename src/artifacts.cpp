#include "artifacts.hpp"
#include "paths.hpp"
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
std::string content_qualification_json(const ContentQualification &qualification)
{
    return "{\"report_sha256\":" + json_string(qualification.report_sha256) +
           ",\"warnings\":" + std::to_string(qualification.warnings) +
           ",\"explained_unexpected\":" + std::to_string(qualification.explained_unexpected) + '}';
}

std::string identity_json(const build::Identity &identity)
{
    auto result = "{\"engine\":" + json_string(identity.engine) +
                  ",\"role\":" + json_string(build::role_name(identity.role)) +
                  ",\"configuration\":" + json_string(build::configuration_name(identity.configuration)) +
                  ",\"platform\":" + json_string(build::platform_name(identity.platform)) +
                  ",\"architecture\":" + json_string(build::architecture_name(identity.architecture));
    if (identity.target)
    {
        result += ",\"target\":" + json_string(*identity.target);
    }

    if (identity.engine_build)
    {
        result += ",\"engine_build\":" + json_string(*identity.engine_build);
    }

    return result + '}';
}

namespace
{
constexpr std::string_view lower_hex = "0123456789abcdef";
constexpr size_t sha256_bytes = 32;

bool is_digest(std::string_view text)
{
    return text.size() == sha256_bytes * 2 && text.find_first_not_of(lower_hex) == std::string_view::npos;
}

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

bool reserved_device(std::string_view component)
{
    auto stem = std::string(component.substr(0, component.find('.')));
    while (stem.ends_with(' '))
    {
        stem.pop_back();
    }

    for (auto &c : stem)
    {
        if (c >= 'a' && c <= 'z')
        {
            c = static_cast<char>(c - 'a' + 'A');
        }
    }

    if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" || stem == "CONIN$" ||
        stem == "CONOUT$")
    {
        return true;
    }

    if (!stem.starts_with("COM") && !stem.starts_with("LPT"))
    {
        return false;
    }

    const auto suffix = std::string_view(stem).substr(3);
    return (suffix.size() == 1 && suffix.front() >= '0' && suffix.front() <= '9') || suffix == "\xc2\xb9" ||
           suffix == "\xc2\xb2" || suffix == "\xc2\xb3";
}

void require_component(std::string_view name)
{
    if (name.empty() || name == "." || name == ".." || name.ends_with('.') || name.ends_with(' ') ||
        name.find_first_of("<>:\"/\\|?*") != std::string_view::npos ||
        std::ranges::any_of(name, [](unsigned char c) { return c < 32 || c == 127; }) ||
        reserved_device(name))
    {
        throw std::invalid_argument("Unsafe artifact path component: " + std::string(name));
    }

#ifdef _WIN32
    if (name.size() > static_cast<size_t>(std::numeric_limits<int>::max()) ||
        !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), static_cast<int>(name.size()),
                             nullptr, 0))
    {
        throw std::invalid_argument("Invalid UTF-8 artifact path");
    }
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
        require_component(utf8(component));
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
                require_component(utf8(component));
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

class Sha256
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

    ~Sha256()
    {
        BCryptDestroyHash(handle);
        BCryptCloseAlgorithmProvider(algorithm, 0);
    }

    Sha256(const Sha256 &) = delete;
    Sha256 &operator=(const Sha256 &) = delete;

    void add(std::span<const unsigned char> bytes)
    {
        if (BCryptHashData(handle, const_cast<unsigned char *>(bytes.data()),
                           static_cast<ULONG>(bytes.size()), 0) != 0)
        {
            throw std::runtime_error("Cannot hash artifact data");
        }
    }

    std::string finish()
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

void flush(const File &file, const fs::path &path)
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

    std::vector<unsigned char> buffer(copy_buffer_bytes);
    Sha256 hash;
    std::uint64_t bytes = 0;
    for (;;)
    {
        if (checkpoint)
        {
            checkpoint();
        }

        DWORD count = 0;
        if (!ReadFile(read.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr))
        {
            windows_error("Cannot read artifact data", source);
        }

        if (!count)
        {
            break;
        }

        hash.add(std::span(buffer).first(count));
        bytes += count;
        if (write)
        {
            write_bytes(*write, buffer.data(), count, target);
        }
    }

    if (write)
    {
        flush(*write, target);
    }

    return {bytes, hash.finish()};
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

void validate_files(const FileInventory &files)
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
            require_component(component);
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
// Stored entries have a canonical layout. Sizes equal the uncompressed sizes,
// names use UTF-8, and timestamps are fixed to the first valid DOS date.
constexpr std::uint32_t local_signature = 0x04034b50;
constexpr std::uint32_t central_signature = 0x02014b50;
constexpr std::uint32_t zip64_end_signature = 0x06064b50;
constexpr std::uint32_t zip64_locator_signature = 0x07064b50;
constexpr std::uint32_t end_signature = 0x06054b50;
constexpr std::uint16_t zip_version = 20;
constexpr std::uint16_t zip64_version = 45;
constexpr std::uint16_t utf8_flag = 1 << 11;
constexpr std::uint16_t stored_method = 0;
constexpr std::uint16_t first_dos_date = (1 << 5) | 1;
constexpr std::uint16_t zip64_extra_id = 1;
constexpr std::uint32_t zip32_limit = UINT32_MAX;
constexpr std::uint16_t zip16_limit = UINT16_MAX;
constexpr size_t local_crc_offset = 14;
constexpr std::uint32_t crc_polynomial = 0xedb88320;
constexpr std::uint64_t zip64_end_body_bytes = 44;

constexpr auto crc_table = [] {
    std::array<std::uint32_t, 256> table{};
    std::uint32_t index = 0;
    for (auto &entry : table)
    {
        auto crc = index++;
        for (int bit = 0; bit != 8; ++bit)
        {
            crc = (crc >> 1) ^ ((crc & 1) ? crc_polynomial : 0);
        }

        entry = crc;
    }

    return table;
}();

class EntryDigest
{
  public:
    void add(std::span<const unsigned char> bytes)
    {
        hash.add(bytes);
        for (const auto byte : bytes)
        {
            crc = (crc >> 8) ^ crc_table[(crc ^ byte) & 0xff];
        }
    }

    std::uint32_t verify(const FileEvidence &evidence, std::string_view name)
    {
        if (hash.finish() != evidence.sha256)
        {
            throw std::runtime_error("ZIP entry digest mismatch: " + std::string(name));
        }

        return ~crc;
    }

  private:
    Sha256 hash;
    std::uint32_t crc = UINT32_MAX;
};

struct ZipEntry
{
    std::string_view name;
    std::uint64_t bytes;
    std::uint64_t offset;
    std::uint32_t crc = 0;
};

class ZipRecord
{
  public:
    void word(std::uint16_t value)
    {
        integer(value);
    }

    void dword(std::uint32_t value)
    {
        integer(value);
    }

    void qword(std::uint64_t value)
    {
        integer(value);
    }

    void name(std::string_view value)
    {
        bytes.insert(bytes.end(), value.begin(), value.end());
    }

    std::vector<unsigned char> bytes;

  private:
    template <class UInt> void integer(UInt value)
    {
        for (size_t byte = 0; byte != sizeof(UInt); ++byte)
        {
            bytes.push_back(static_cast<unsigned char>(value & 0xff));
            value >>= 8;
        }
    }
};

ZipRecord entry_record(const ZipEntry &entry, bool central)
{
    const bool large_size = entry.bytes >= zip32_limit;
    const bool large_offset = central && entry.offset >= zip32_limit;
    const auto version = large_size || large_offset ? zip64_version : zip_version;
    const auto extra_data = static_cast<std::uint16_t>((large_size ? 2 * sizeof(std::uint64_t) : 0) +
                                                       (large_offset ? sizeof(std::uint64_t) : 0));
    const auto size_field = large_size ? zip32_limit : static_cast<std::uint32_t>(entry.bytes);
    ZipRecord record;
    record.dword(central ? central_signature : local_signature);
    if (central)
    {
        record.word(version); // Created on a DOS-compatible system.
    }

    record.word(version);
    record.word(utf8_flag);
    record.word(stored_method);
    record.word(0); // DOS time.
    record.word(first_dos_date);
    record.dword(entry.crc);
    record.dword(size_field);
    record.dword(size_field);
    record.word(static_cast<std::uint16_t>(entry.name.size()));
    record.word(extra_data ? static_cast<std::uint16_t>(2 * sizeof(std::uint16_t) + extra_data) : 0);
    if (central)
    {
        record.word(0);  // Comment length.
        record.word(0);  // Disk number.
        record.word(0);  // Internal attributes.
        record.dword(0); // External attributes. All members are regular files.
        record.dword(large_offset ? zip32_limit : static_cast<std::uint32_t>(entry.offset));
    }

    record.name(entry.name);
    if (extra_data)
    {
        record.word(zip64_extra_id);
        record.word(extra_data);
    }

    if (large_size)
    {
        record.qword(entry.bytes);
        record.qword(entry.bytes);
    }

    if (large_offset)
    {
        record.qword(entry.offset);
    }

    return record;
}

ZipRecord end_records(size_t count, std::uint64_t start, std::uint64_t end)
{
    const auto size = end - start;
    ZipRecord record;
    if (count >= zip16_limit || size >= zip32_limit || start >= zip32_limit)
    {
        record.dword(zip64_end_signature);
        record.qword(zip64_end_body_bytes);
        record.word(zip64_version);
        record.word(zip64_version);
        record.dword(0); // This disk.
        record.dword(0); // Central directory disk.
        record.qword(count);
        record.qword(count);
        record.qword(size);
        record.qword(start);
        record.dword(zip64_locator_signature);
        record.dword(0); // End record disk.
        record.qword(end);
        record.dword(1); // Total disks.
    }

    const auto short_count = static_cast<std::uint16_t>(std::min<size_t>(count, zip16_limit));
    record.dword(end_signature);
    record.word(0);
    record.word(0);
    record.word(short_count);
    record.word(short_count);
    record.dword(static_cast<std::uint32_t>(std::min<std::uint64_t>(size, zip32_limit)));
    record.dword(static_cast<std::uint32_t>(std::min<std::uint64_t>(start, zip32_limit)));
    record.word(0); // Archive comment length.
    return record;
}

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

void write_record(const File &file, const fs::path &path, const ZipRecord &record)
{
    write_bytes(file, record.bytes.data(), static_cast<DWORD>(record.bytes.size()), path);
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

template <class Transfer>
void transfer_entry(std::span<unsigned char> buffer, std::uint64_t bytes,
                    const std::function<void()> &checkpoint, const Transfer &transfer)
{
    while (bytes != 0)
    {
        if (checkpoint)
        {
            checkpoint();
        }

        const auto chunk = static_cast<size_t>(std::min<std::uint64_t>(bytes, buffer.size()));
        transfer(buffer.first(chunk));
        bytes -= chunk;
    }
}

void write_zip(const File &output, const fs::path &path, const fs::path &stage,
               const FileInventory &inventory, const std::function<void()> &checkpoint)
{
    std::vector<ZipEntry> entries;
    entries.reserve(inventory.size());
    std::vector<unsigned char> buffer(copy_buffer_bytes);
    for (const auto &[name, evidence] : inventory)
    {
        if (checkpoint)
        {
            checkpoint();
        }

        const auto source = stage / from_utf8(name);
        const File input(source, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
        ZipEntry entry{name, evidence.bytes, file_position(output, path)};
        write_record(output, path, entry_record(entry, false));
        EntryDigest digest;
        transfer_entry(buffer, entry.bytes, checkpoint, [&](auto chunk) {
            read_exact(input, source, chunk);
            digest.add(chunk);
            write_bytes(output, chunk.data(), static_cast<DWORD>(chunk.size()), path);
        });
        require_eof(input, source);
        entry.crc = digest.verify(evidence, name);
        const auto end = file_position(output, path);
        file_position(output, path, FILE_BEGIN, entry.offset + local_crc_offset);
        ZipRecord crc;
        crc.dword(entry.crc);
        write_record(output, path, crc);
        file_position(output, path, FILE_BEGIN, end);
        entries.push_back(entry);
    }

    const auto central_start = file_position(output, path);
    for (const auto &entry : entries)
    {
        if (checkpoint)
        {
            checkpoint();
        }

        write_record(output, path, entry_record(entry, true));
    }

    write_record(output, path, end_records(entries.size(), central_start, file_position(output, path)));
    flush(output, path);
}

class ZipReader
{
  public:
    ZipReader(const File &input, const fs::path &path) : input(input), path(path)
    {
    }

    void read(std::span<unsigned char> bytes)
    {
        read_exact(input, path, bytes);
        hash.add(bytes);
        position += bytes.size();
    }

    void expect(const ZipRecord &expected)
    {
        std::vector<unsigned char> actual(expected.bytes.size());
        read(actual);
        if (actual != expected.bytes)
        {
            throw std::runtime_error("ZIP structure does not match the inventory: " + utf8(path));
        }
    }

    FileEvidence finish()
    {
        require_eof(input, path);
        return {position, hash.finish()};
    }

    std::uint64_t position = 0;

  private:
    const File &input;
    const fs::path &path;
    Sha256 hash;
};

FileEvidence read_zip(const File &input, const fs::path &path, const FileInventory &inventory,
                      const std::function<void()> &checkpoint)
{
    ZipReader reader(input, path);
    std::vector<ZipEntry> entries;
    entries.reserve(inventory.size());
    std::vector<unsigned char> buffer(copy_buffer_bytes);
    // Walk records from byte zero using independently known names and sizes. ZIP offsets
    // and lengths are never trusted for reads. Every central and end record is checked.
    for (const auto &[name, evidence] : inventory)
    {
        if (checkpoint)
        {
            checkpoint();
        }

        ZipEntry entry{name, evidence.bytes, reader.position};
        auto expected = entry_record(entry, false);
        std::vector<unsigned char> header(expected.bytes.size());
        reader.read(header);
        const auto crc_bytes = std::span(header).subspan<local_crc_offset, sizeof(entry.crc)>();
        for (size_t byte = 0; byte != crc_bytes.size(); ++byte)
        {
            entry.crc |= static_cast<std::uint32_t>(crc_bytes[byte]) << (byte * 8);
        }

        expected = entry_record(entry, false);
        if (header != expected.bytes)
        {
            throw std::runtime_error("Invalid ZIP local record: " + std::string(name));
        }

        EntryDigest digest;
        transfer_entry(buffer, entry.bytes, checkpoint, [&](auto chunk) {
            reader.read(chunk);
            digest.add(chunk);
        });
        if (entry.crc != digest.verify(evidence, name))
        {
            throw std::runtime_error("ZIP entry CRC mismatch: " + std::string(name));
        }

        entries.push_back(entry);
    }

    const auto central_start = reader.position;
    for (const auto &entry : entries)
    {
        if (checkpoint)
        {
            checkpoint();
        }

        reader.expect(entry_record(entry, true));
    }

    reader.expect(end_records(entries.size(), central_start, reader.position));
    return reader.finish();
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

constexpr unsigned content_identity_schema = 1;

std::string files_json(const FileInventory &files)
{
    std::string result = "[";
    std::string_view separator;
    for (const auto &[path, file] : files)
    {
        result += separator;
        result += "{\"path\":" + json_string(path) + ",\"bytes\":" + std::to_string(file.bytes) +
                  ",\"sha256\":" + json_string(file.sha256) + "}";
        separator = ",";
    }

    return result + ']';
}

enum class DirectorySchema
{
    Legacy = 1,
    ResolvedBuild = 2,
};

std::string provenance_json(const Origin &origin)
{
    if (origin.source_provider != SourceProvider::Perforce && !origin.engine_import_changelist)
    {
        return {};
    }

    std::string result;
    if (origin.source_provider)
    {
        result += ",\"source_provider\":" + json_string(source_provider_name(*origin.source_provider));
    }

    if (origin.source_revision)
    {
        result += ",\"source_revision\":" + json_string(*origin.source_revision);
    }

    if (origin.source_changelist)
    {
        result += ",\"source_changelist\":" + std::to_string(*origin.source_changelist);
    }

    if (origin.stream_changelist)
    {
        result += ",\"stream_changelist\":" + std::to_string(*origin.stream_changelist);
    }

    if (origin.editor_code_changelist)
    {
        result += ",\"editor_code_changelist\":" + std::to_string(*origin.editor_code_changelist) +
                  ",\"editor_stream_sha256\":" + json_string(*origin.editor_stream_sha256) +
                  ",\"editor_inputs_sha256\":" + json_string(*origin.editor_inputs_sha256);
    }

    if (origin.source_code_changelist)
    {
        result += ",\"source_code_changelist\":" + std::to_string(*origin.source_code_changelist);
    }

    if (origin.engine_import_changelist)
    {
        result += ",\"engine_revision\":" + json_string(*origin.engine_revision) +
                  ",\"engine_build_changelist\":" + std::to_string(*origin.engine_build_changelist) +
                  ",\"engine_import_changelist\":" + std::to_string(*origin.engine_import_changelist) +
                  ",\"engine_import_sha256\":" + json_string(*origin.engine_import_sha256);
    }

    return result;
}

std::string directory_manifest(std::string_view store, const Manifest &manifest, DirectorySchema schema)
{
    const auto strict_game_type = manifest.strict_game->container == PackageContainer::IoStore
                                      ? "unreal-selected-scene-iostore"
                                      : "unreal-selected-scene-pak";
    constexpr std::string_view legacy_game_type = "unreal-win64-development-legacy-pak";
    auto result =
        "{\"schema\":" + std::to_string(static_cast<unsigned>(schema)) + ",\"store\":" + json_string(store) +
        ",\"type\":" + json_string(schema == DirectorySchema::Legacy ? legacy_game_type : strict_game_type);
    if (schema == DirectorySchema::ResolvedBuild)
    {
        result += ",\"identity\":" + identity_json(manifest.origin.build.value());
        result += provenance_json(manifest.origin);
    }

    if (const auto &policy = manifest.strict_game->content_policy)
    {
        result += ",\"content_policy\":" + content_qualification_json(*policy);
    }

    return result + ",\"files\":" + files_json(manifest.files) + '}';
}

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
        flush(owner, marker);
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
constexpr std::string_view archive_manifest_filename = "manifest.json";
constexpr std::string_view latest_filename = "latest.json";
constexpr size_t latest_digest_length = sha256_bytes * 2;
constexpr size_t latest_record_limit = 256;

void write_document(const fs::path &path, std::string_view text)
{
    const File file(path, GENERIC_WRITE, 0, CREATE_NEW);
    write_bytes(file, text.data(), static_cast<DWORD>(text.size()), path);
    flush(file, path);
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
                                               const FileEvidence &expected, const std::string &manifest,
                                               const std::string &receipt_prefix,
                                               const std::function<void()> &checkpoint)
{
    const auto receipt = directory / receipt_filename;
    const auto manifest_path = directory / archive_manifest_filename;
    const auto zip = directory / archive_name;
    const auto text = read_document(receipt, receipt_prefix.size() + latest_digest_length + 4);
    constexpr std::string_view suffix = "}\n";
    if (!text.starts_with(receipt_prefix) || !text.ends_with(suffix))
    {
        throw std::runtime_error("Conflicting committed archive receipt: " + utf8(receipt));
    }

    const auto previous = std::string_view(text).substr(receipt_prefix.size(),
                                                        text.size() - receipt_prefix.size() - suffix.size());
    std::optional<std::string> latest_predecessor;
    if (previous.size() == latest_digest_length + 2 && previous.front() == '"' && previous.back() == '"' &&
        is_digest(previous.substr(1, latest_digest_length)))
    {
        latest_predecessor = previous.substr(1, latest_digest_length);
    }
    else if (previous != "null")
    {
        throw std::runtime_error("Conflicting latest predecessor in archive receipt: " + utf8(receipt));
    }

    for (const auto &entry : fs::directory_iterator(directory))
    {
        if (entry.path() != receipt && entry.path() != manifest_path && entry.path() != zip)
        {
            throw std::runtime_error("Unexpected entry in committed archive drop: " + utf8(entry.path()));
        }
    }

    if (read_document(manifest_path, manifest.size()) != manifest ||
        stream_file(zip, {}, checkpoint) != expected)
    {
        throw std::runtime_error("Conflicting committed archive evidence: " + utf8(directory));
    }

    return latest_predecessor;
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

std::string json_string(std::string_view value)
{
    std::string result = "\"";
    for (const unsigned char c : value)
    {
        if (c == '"' || c == '\\')
        {
            result += '\\';
            result += static_cast<char>(c);
        }
        else if (c < 32)
        {
            result += "\\u00";
            result += lower_hex[c >> 4];
            result += lower_hex[c & 15];
        }
        else
        {
            result += static_cast<char>(c);
        }
    }

    return result + '"';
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
        require_component(utf8(component));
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

void validate_path_component(std::string_view component)
{
    require_component(component);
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

std::string_view product_name(const ProductDescriptor &product)
{
    if (const auto *game = std::get_if<GamePackage>(&product))
    {
        switch (game->role)
        {
        case build::BuildRole::Game:
        case build::BuildRole::Client:
        case build::BuildRole::Server:
            return "game-package";
        default:
            throw std::invalid_argument("Invalid game package role");
        }
    }

    if (std::holds_alternative<EditorBundle>(product))
    {
        return "editor-bundle";
    }

    return "tool-bundle";
}

std::string_view source_provider_name(SourceProvider provider)
{
    switch (provider)
    {
    case SourceProvider::Git:
        return "git";
    case SourceProvider::Perforce:
        return "perforce";
    }

    throw std::invalid_argument("Invalid artifact source provider");
}

void validate_logical_name(std::string_view name)
{
    try
    {
        require_component(name);
    }
    catch (const std::invalid_argument &)
    {
        throw std::invalid_argument("Unsafe artifact name: expected a single portable filename stem");
    }

    if (invalid_utf8(name))
    {
        throw std::invalid_argument("Invalid UTF-8 in artifact name");
    }

    // UTF-8 encodes C1 control characters as C2 80 through C2 9F.
    for (size_t byte = name.find('\xc2'); byte != name.npos; byte = name.find('\xc2', byte + 1))
    {
        const auto next = static_cast<unsigned char>(name[byte + 1]);
        if (next >= 0x80 && next <= 0x9f)
        {
            throw std::invalid_argument("Control character in artifact name");
        }
    }

    if (name.find("${") != name.npos)
    {
        throw std::invalid_argument("Unresolved interpolation in artifact name");
    }
}

std::string default_logical_name(const ProductDescriptor &product, const Origin &origin)
{
    if (!origin.project || !origin.build)
    {
        throw std::invalid_argument("Default artifact name requires a project and resolved build");
    }

    const auto &identity = *origin.build;
    auto base = identity.target ? *identity.target : utf8(from_utf8(*origin.project).stem());
    const auto suffix = std::holds_alternative<EditorBundle>(product)
                            ? build::role_label(build::BuildRole::Editor)
                            : build::role_label(identity.role);
    if (!identity.target && identity.role != build::BuildRole::Game)
    {
        const auto fold = [](char c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; };
        if (base.size() < suffix.size() ||
            !std::ranges::equal(std::string_view(base).substr(base.size() - suffix.size()), suffix, {}, fold,
                                fold))
        {
            base += suffix;
        }
    }

    return base + "-" + std::string(build::native_platform_name(identity.platform)) + "-" +
           std::string(build::configuration_label(identity.configuration));
}

void validate_manifest(const Manifest &manifest)
{
    if (manifest.logical_name)
    {
        validate_logical_name(*manifest.logical_name);
    }

    product_name(manifest.product);
    validate_files(manifest.files);

    const auto &origin = manifest.origin;
    if (origin.project == std::string{} || origin.engine_revision == std::string{} ||
        origin.source_revision == std::string{})
    {
        throw std::invalid_argument("Artifact origin contains empty metadata");
    }

    if (origin.source_provider)
    {
        source_provider_name(*origin.source_provider);
    }

    if ((origin.source_provider == SourceProvider::Perforce &&
         (!origin.source_changelist || *origin.source_changelist <= 0 ||
          origin.source_revision != std::to_string(*origin.source_changelist))) ||
        (origin.source_changelist && origin.source_provider != SourceProvider::Perforce) ||
        (origin.source_code_changelist && (!origin.source_changelist || *origin.source_code_changelist <= 0 ||
                                           *origin.source_code_changelist > *origin.source_changelist)) ||
        (origin.engine_import_changelist &&
         (*origin.engine_import_changelist <= 0 || !origin.engine_revision || !origin.engine_import_sha256 ||
          !is_digest(*origin.engine_import_sha256))) ||
        (origin.engine_import_changelist &&
         (!origin.engine_build_changelist || *origin.engine_build_changelist < 0)) ||
        ((origin.engine_import_sha256 || origin.engine_build_changelist) && !origin.engine_import_changelist))
    {
        throw std::invalid_argument("Artifact origin contains inconsistent source provenance");
    }

    if (origin.stream_changelist || origin.editor_code_changelist || origin.editor_stream_sha256 ||
        origin.editor_inputs_sha256)
    {
        if (!std::holds_alternative<EditorBundle>(manifest.product) || !origin.source_changelist ||
            !origin.stream_changelist || !origin.editor_code_changelist || !origin.engine_import_changelist ||
            !origin.editor_stream_sha256 || !is_digest(*origin.editor_stream_sha256) ||
            !origin.editor_inputs_sha256 || !is_digest(*origin.editor_inputs_sha256) ||
            *origin.editor_code_changelist < *origin.engine_import_changelist ||
            *origin.editor_code_changelist > *origin.stream_changelist ||
            *origin.source_changelist > *origin.stream_changelist ||
            origin.engine_build_changelist != origin.editor_code_changelist)
        {
            throw std::invalid_argument("Artifact origin contains inconsistent UGS version provenance");
        }
    }

    if (origin.build)
    {
        const auto &identity = *origin.build;
        const auto *game = std::get_if<GamePackage>(&manifest.product);
        const auto expected_role =
            game ? game->role
                 : (std::holds_alternative<EditorBundle>(manifest.product) ? build::BuildRole::Editor
                                                                           : build::BuildRole::Program);
        if (identity.role != expected_role || identity.engine.empty() ||
            (identity.target && !build::valid_target_name(*identity.target)) ||
            identity.engine_build == std::string{})
        {
            throw std::invalid_argument("Invalid artifact build identity");
        }

        build::configuration_name(identity.configuration);
        build::platform_name(identity.platform);
        build::architecture_name(identity.architecture);
    }

    if (manifest.strict_game)
    {
        const auto &qualification = *manifest.strict_game;
        const std::set<std::string_view, std::less<>> scenes(qualification.scenes.begin(),
                                                             qualification.scenes.end());
        if (!std::holds_alternative<GamePackage>(manifest.product) ||
            qualification.container == PackageContainer::ProjectDefault || scenes.empty() ||
            scenes.contains("") || scenes.size() != qualification.scenes.size() ||
            (qualification.boot_scene && !scenes.contains(*qualification.boot_scene)) ||
            (qualification.content_policy &&
             (!is_digest(qualification.content_policy->report_sha256) ||
              qualification.content_policy->explained_unexpected > qualification.content_policy->warnings)))
        {
            throw std::invalid_argument("Invalid strict game package qualification");
        }
    }
}

namespace
{
ContentIdentity identify_content(const Manifest &manifest)
{
#ifdef _WIN32
    auto canonical = "{\"schema\":" + std::to_string(content_identity_schema) +
                     ",\"product\":" + json_string(product_name(manifest.product));
    if (const auto *game = std::get_if<GamePackage>(&manifest.product))
    {
        canonical += ",\"role\":" + json_string(build::role_name(game->role));
    }

    canonical += ",\"files\":" + files_json(manifest.files) + '}';
    return {sha256(canonical)};
#else
    (void)manifest;
    throw std::runtime_error("Artifact content hashing is unavailable on this host");
#endif
}
} // namespace

ContentIdentity content_identity(const Manifest &manifest)
{
    validate_manifest(manifest);
    return identify_content(manifest);
}

ArchiveVersion editor_archive_version(const VerifiedEditorArchive &entry,
                                      const std::function<void()> &checkpoint)
{
    const auto &manifest = entry.product.manifest();
    if (verify_zip(entry.archive.path, manifest.files, checkpoint) != entry.archive.archive)
    {
        throw std::invalid_argument("UGS archive no longer matches its verified inventory");
    }

    return editor_archive_version(manifest, entry.archive);
}

ArchiveVersion editor_archive_version(const Manifest &manifest, const ZipExport &archive)
{
    if (!std::holds_alternative<EditorBundle>(manifest.product) || !manifest.origin.editor_code_changelist ||
        !manifest.origin.build || !manifest.logical_name ||
        archive.path.filename() != from_utf8(zip_filename(*manifest.logical_name)) ||
        content_identity(manifest) != archive.content)
    {
        throw std::invalid_argument("UGS archive or version provenance is incomplete or conflicts");
    }

    const auto &origin = manifest.origin;
    const auto &build = *origin.build;
#ifdef _WIN32
    const auto channel = json_string(*manifest.logical_name) + json_string(origin.project.value_or("")) +
                         json_string(origin.editor_stream_sha256.value_or("")) + json_string(build.engine) +
                         json_string(build::role_name(build.role)) +
                         json_string(build::configuration_name(build.configuration)) +
                         json_string(build::platform_name(build.platform)) +
                         json_string(build::architecture_name(build.architecture)) +
                         json_string(build.target.value_or(""));
    return {*origin.editor_code_changelist, origin.source_changelist, sha256(channel),
            sha256(origin.editor_inputs_sha256.value_or("") + origin.engine_import_sha256.value_or(""))};
#else
    (void)build;
    throw std::runtime_error("UGS archive evidence requires Windows");
#endif
}

EditorArchiveDecision archive_update(const ArchiveVersion &candidate,
                                     const std::optional<ArchiveVersion> &previous)
{
    if (!previous)
    {
        return EditorArchiveDecision::Publish;
    }

    if (candidate.channel_sha256 != previous->channel_sha256 || candidate.code_change < previous->code_change)
    {
        throw std::invalid_argument("UGS archive belongs to a different channel or would downgrade it");
    }

    if (candidate.code_change > previous->code_change)
    {
        return !candidate.project_change && candidate.inputs_sha256 == previous->inputs_sha256
                   ? EditorArchiveDecision::Reuse
                   : EditorArchiveDecision::Publish;
    }

    if (candidate.inputs_sha256 != previous->inputs_sha256)
    {
        throw std::invalid_argument("UGS archives disagree about inputs for the same code changelist");
    }

    return EditorArchiveDecision::Reuse;
}

EditorArchiveDecision editor_archive_update(const VerifiedEditorArchive &candidate,
                                            const std::optional<VerifiedEditorArchive> &previous,
                                            const std::function<void()> &checkpoint)
{
    const auto next = editor_archive_version(candidate, checkpoint);
    return archive_update(next, previous ? std::optional(editor_archive_version(*previous, checkpoint))
                                         : std::nullopt);
}

std::string editor_bundle_receipt(const VerifiedProduct &product, const ZipExport &archive)
{
#ifdef _WIN32
    const auto &manifest = product.manifest();
    if (!std::holds_alternative<EditorBundle>(manifest.product) || !manifest.origin.editor_code_changelist ||
        !manifest.logical_name || !manifest.origin.build || archive.content != content_identity(manifest))
    {
        throw std::invalid_argument("UGS receipt requires a matching verified Editor bundle and ZIP");
    }

    return "{\"schema\":1,\"product\":\"editor_bundle\",\"format\":\"ugs\",\"name\":" +
           json_string(*manifest.logical_name) + ",\"identity\":" + identity_json(*manifest.origin.build) +
           provenance_json(manifest.origin) +
           ",\"archive\":{\"name\":" + json_string(zip_filename(*manifest.logical_name)) +
           ",\"bytes\":" + std::to_string(archive.archive.bytes) +
           ",\"sha256\":" + json_string(archive.archive.sha256) +
           "},\"content_sha256\":" + json_string(archive.content.sha256) +
           ",\"files\":" + files_json(manifest.files) + "}\n";
#else
    static_cast<void>(product);
    static_cast<void>(archive);
    throw std::runtime_error("UGS editor bundles require Windows");
#endif
}

VerifiedProduct::VerifiedProduct(Manifest manifest, fs::path stage, bool legacy_schema1,
                                 fs::path content_report)
    : evidence(std::move(manifest)), stage_path(std::move(stage)), content_report(std::move(content_report)),
      legacy_schema1(legacy_schema1)
{
}

const Manifest &VerifiedProduct::manifest() const
{
    return evidence;
}

const fs::path &VerifiedProduct::stage() const
{
    return stage_path;
}

void VerifiedProduct::verify_content_report(const std::function<void()> &checkpoint) const
{
    if (evidence.strict_game && evidence.strict_game->content_policy &&
        (content_report.empty() ||
         measure(content_report, checkpoint).sha256 != evidence.strict_game->content_policy->report_sha256))
    {
        throw std::runtime_error("Content report does not match the verified package evidence");
    }
}

std::string zip_filename(std::string_view stem)
{
    validate_logical_name(stem);
    return std::string(stem) + ".zip";
}

FileEvidence verify_zip(const fs::path &path, const FileInventory &inventory,
                        const std::function<void()> &checkpoint)
{
#ifdef _WIN32
    validate_files(inventory);
    check_zip_name_lengths(inventory);
    const auto absolute = fs::absolute(path).make_preferred();
    require_component(utf8(absolute.filename()));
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
    require_component(utf8(absolute.filename()));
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
    write_zip(archive.file, archive.path, stage, inventory, checkpoint);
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

Receipt publish_verified(PublicationProvider &provider, const PublicationRequest &request,
                         const VerifiedProduct &product, const std::function<void()> &checkpoint)
{
    const auto &manifest = product.manifest();
    validate_manifest(manifest);
    if (request.store.empty() || product.stage().empty())
    {
        throw std::invalid_argument("Incomplete artifact publication request");
    }

    if (request.logical_name)
    {
        validate_logical_name(*request.logical_name);
    }

    if (manifest.logical_name && manifest.logical_name != request.logical_name)
    {
        throw std::invalid_argument("Verified product name does not match the planned publication");
    }

    if (manifest.product != request.product || !manifest.origin.build ||
        !manifest.origin.build->matches(request.planned_build))
    {
        throw std::runtime_error("Verified product identity does not match the planned publication");
    }

    if (const auto *game = std::get_if<GamePackage>(&manifest.product))
    {
        const auto &identity = *manifest.origin.build;
        if (game->role != build::BuildRole::Game || identity.platform != build::TargetPlatform::Windows ||
            identity.architecture != build::Architecture::X64 ||
            (identity.configuration != build::BuildConfiguration::Development &&
             identity.configuration != build::BuildConfiguration::DebugGame &&
             identity.configuration != build::BuildConfiguration::Shipping) ||
            !identity.engine_build || !manifest.strict_game)
        {
            throw std::invalid_argument("Publication requires a qualified strict game package");
        }
    }
    else
    {
        throw std::invalid_argument("No publication verifier is available for " +
                                    std::string(product_name(manifest.product)));
    }

    product.verify_content_report(checkpoint);
#ifdef _WIN32
    if (request.archive && manifest.strict_game->content_policy)
    {
        verify_tree(fs::absolute(product.stage()), {}, manifest.files, checkpoint);
    }
#endif
    auto content = identify_content(manifest);
    return {std::move(content), provider.commit(request, product, checkpoint)};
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
    const auto contents = directory_manifest(request.store, manifest, DirectorySchema::ResolvedBuild);
    if (contents.size() >= std::numeric_limits<DWORD>::max() - 256)
    {
        throw std::invalid_argument("Artifact manifest exceeds the supported size");
    }

    const auto key = sha256(contents);
    const auto receipt_text = [](std::string_view product_key, std::string_view product_manifest) {
        return "{\"key\":" + json_string(product_key) + ",\"manifest\":" + std::string(product_manifest) +
               "}\n";
    };
    const auto receipt = receipt_text(key, contents);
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
        const auto old_manifest = directory_manifest(request.store, manifest, DirectorySchema::Legacy);
        const auto old_key = sha256(old_manifest);
        if (auto committed = replay(old_key, receipt_text(old_key, old_manifest)))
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
            flush(file, marker);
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

    const auto build_manifest = directory_manifest(request.store, manifest, DirectorySchema::ResolvedBuild);
    const auto key = sha256(build_manifest);
    const auto manifest_text = build_manifest + '\n';
    const auto receipt_prefix =
        "{\"schema\":1,\"key\":" + json_string(key) + ",\"content_sha256\":" + json_string(content.sha256) +
        ",\"manifest_sha256\":" + json_string(sha256(manifest_text)) +
        ",\"archive\":{\"path\":" + json_string(name) +
        ",\"bytes\":" + std::to_string(archive->archive.bytes) +
        ",\"sha256\":" + json_string(archive->archive.sha256) + '}' +
        (archive->content_policy
             ? ",\"content_policy\":" + content_qualification_json(*archive->content_policy)
             : "") +
        ",\"previous_latest_sha256\":";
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
        return verify_archive_drop(directory, filename, archive->archive, manifest_text, receipt_prefix,
                                   checkpoint);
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
        write_document(drop / receipt_filename, receipt_prefix + predecessor + "}\n");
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

    const auto policy_evidence =
        archive.content_policy ? content_qualification_json(*archive.content_policy) : std::string{};
    const auto filename =
        zip_filename(request.logical_name.value_or(default_logical_name(manifest.product, manifest.origin)));
    const auto &evidence = archive.archive;
    const auto destination = sha256(options.endpoint);
    const auto method = options.method == HttpMethod::Post ? "post" : "put";
    std::string header_identity;
    for (const auto &[name, value] : options.headers)
    {
        header_identity += json_string(name) + ':' + json_string(value) + '\n';
    }

    const auto key =
        sha256("darkhephy-http-v1\n" + destination + '\n' + method + '\n' +
               identity_json(*manifest.origin.build) + '\n' + content.sha256 + '\n' + evidence.sha256 + '\n' +
               filename + '\n' + options.file_field + '\n' + options.metadata_field + '\n' +
               (options.json ? "json\n" : "binary\n") + header_identity + settings.metadata +
               (policy_evidence.empty() ? "" : "\n" + policy_evidence) + provenance_json(manifest.origin));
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
    const auto summary =
        "{\"schema\":1,\"provider\":\"http\",\"key\":" + json_string(key) +
        ",\"destination_sha256\":" + json_string(destination) + ",\"method\":" + json_string(method) +
        ",\"content_sha256\":" + json_string(content.sha256) +
        ",\"archive\":{\"name\":" + json_string(filename) + ",\"bytes\":" + std::to_string(evidence.bytes) +
        ",\"sha256\":" + json_string(evidence.sha256) + '}' +
        (policy_evidence.empty() ? "" : ",\"content_policy\":" + policy_evidence) +
        provenance_json(manifest.origin) + "}\n";
    const auto verify_replay_source = [&] {
        if (archive.content_policy && measure(archive.path, checkpoint) != evidence)
        {
            throw std::runtime_error("HTTP publication source does not match the verified ZIP");
        }
    };
    const PublicationLocation location{key, path_utf8(receipt)};
    if (inspect_path(receipt) != PathKind::Missing)
    {
        if (read_document(receipt, summary.size()) != summary)
        {
            throw std::runtime_error("HTTP publication receipt conflicts with verified evidence");
        }

        verify_replay_source();
        return location;
    }

    if (inspect_path(confirming) != PathKind::Missing)
    {
        if (read_document(confirming, summary.size()) != summary)
        {
            throw std::runtime_error("Incomplete HTTP receipt requires operator reconciliation");
        }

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
