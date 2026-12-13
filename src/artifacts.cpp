#include "artifacts.hpp"
#include "paths.hpp"
#include <algorithm>
#include <array>
#include <chrono>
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
#pragma comment(lib, "bcrypt.lib")
#endif

namespace fs = std::filesystem;

namespace dh::artifacts
{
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
fs::path win32_path(const fs::path &path)
{
    auto native = fs::path(path).make_preferred().native();
    if (native.starts_with(L"\\\\"))
    {
        return L"\\\\?\\UNC\\" + native.substr(2);
    }

    return L"\\\\?\\" + native;
}

#endif

PathKind inspect_path(const fs::path &path)
{
#ifdef _WIN32
    const auto attributes = GetFileAttributesW(win32_path(path).c_str());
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
    explicit DirectoryPins(const fs::path &root)
    {
        try
        {
            auto current = root.root_path();
            for (const auto &component : root.relative_path())
            {
                require_component(utf8(component));
                current /= component;
                if (!is_share_root(current) && inspect_path(current) == PathKind::Missing)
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
        const auto handle = CreateFileW(win32_path(directory).c_str(), FILE_READ_ATTRIBUTES,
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
        : handle(CreateFileW(win32_path(path).c_str(), access, sharing, nullptr, disposition,
                             FILE_FLAG_OPEN_REPARSE_POINT, nullptr))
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

FileEvidence stream_file(const fs::path &source, const fs::path &target,
                         const std::function<void()> &checkpoint)
{
    const File read(source, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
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

std::string directory_manifest(std::string_view store, const Manifest &manifest, DirectorySchema schema)
{
    constexpr std::string_view strict_game_type = "unreal-selected-scene-pak";
    constexpr std::string_view legacy_game_type = "unreal-win64-development-legacy-pak";
    auto result =
        "{\"schema\":" + std::to_string(static_cast<unsigned>(schema)) + ",\"store\":" + json_string(store) +
        ",\"type\":" + json_string(schema == DirectorySchema::Legacy ? legacy_game_type : strict_game_type);
    if (schema == DirectorySchema::ResolvedBuild)
    {
        result += ",\"identity\":" + identity_json(manifest.origin.build.value());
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

void rename_exclusive(const fs::path &from, const fs::path &to)
{
    if (!MoveFileExW(win32_path(from).c_str(), win32_path(to).c_str(), MOVEFILE_WRITE_THROUGH))
    {
        windows_error("Exclusive atomic artifact rename failed", to);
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
    if (MoveFileExW(win32_path(from).c_str(), win32_path(to).c_str(), MOVEFILE_WRITE_THROUGH))
    {
        throw std::runtime_error("Destination overwrote an existing directory during the commit probe");
    }

    const auto error = GetLastError();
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

fs::path resolve_destination(const fs::path &base, const fs::path &root, std::string_view configured)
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
    check_directories(anchor, true);
    if (!contains_path(anchor, destination))
    {
        throw std::invalid_argument("Artifact destination is outside the allowed root: " + utf8(destination));
    }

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
        if (!std::holds_alternative<GamePackage>(manifest.product) || scenes.empty() || scenes.contains("") ||
            scenes.size() != qualification.scenes.size() ||
            (qualification.boot_scene && !scenes.contains(*qualification.boot_scene)))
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

VerifiedProduct::VerifiedProduct(Manifest manifest, fs::path stage, bool legacy_schema1)
    : evidence(std::move(manifest)), stage_path(std::move(stage)), legacy_schema1(legacy_schema1)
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

    auto content = identify_content(manifest);
    return {std::move(content), provider.commit(request, product, checkpoint)};
}

PublicationLocation DirectoryProvider::commit(const PublicationRequest &request,
                                              const VerifiedProduct &product,
                                              const std::function<void()> &checkpoint)
{
#ifdef _WIN32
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
    const auto lock_path = root / lock_filename;
    const File lock(lock_path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, OPEN_ALWAYS);
    const auto deadline = std::chrono::steady_clock::now() + lock_timeout;
    while (!try_lock(lock))
    {
        if (checkpoint)
        {
            checkpoint();
        }

        if (std::chrono::steady_clock::now() >= deadline)
        {
            throw std::runtime_error("Timed out waiting for the artifact store lock");
        }

        std::this_thread::sleep_for(lock_poll_interval);
    }

    require_exclusion(lock_path);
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

    if (product.legacy_schema1)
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
} // namespace dh::artifacts
