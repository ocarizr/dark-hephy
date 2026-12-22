#pragma once

#ifdef _WIN32
#include "darkhephy/platform_contracts/effects.hpp"
#include "darkhephy/platform_contracts/publication_paths.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <thread>
#include <vector>
#include <windows.h>
#pragma comment(lib, "bcrypt.lib")
#include <bcrypt.h>

namespace dh::platform::windows_files
{
namespace fs = std::filesystem;

inline constexpr auto lock_timeout = std::chrono::minutes(15);
inline constexpr auto lock_poll_interval = std::chrono::milliseconds(100);

[[noreturn]] inline void windows_error(const char *message, const fs::path &path,
                                       DWORD error = GetLastError())
{
    throw fs::filesystem_error(message, path,
                               std::error_code(static_cast<int>(error), std::system_category()));
}

class DirectoryPins
{
  public:
    explicit DirectoryPins(const fs::path &root, void (*validate_component)(std::string_view),
                           bool create = true)
    {
        try
        {
            auto current = root.root_path();
            for (const auto &component : root.relative_path())
            {
                validate_component(generic_path_utf8(component));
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
            throw std::invalid_argument("Unsafe artifact directory: " + generic_path_utf8(directory));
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
            throw std::invalid_argument("Unsafe artifact file or hard link: " + generic_path_utf8(path));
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

inline std::uint64_t file_position(const File &file, const fs::path &path,
                                   std::optional<std::uint64_t> offset = {})
{
    LARGE_INTEGER result{};
    const auto distance = offset.value_or(0);
    if (distance > static_cast<std::uint64_t>(std::numeric_limits<LONGLONG>::max()) ||
        !SetFilePointerEx(file.get(), LARGE_INTEGER{.QuadPart = static_cast<LONGLONG>(distance)}, &result,
                          offset ? FILE_BEGIN : FILE_CURRENT))
    {
        windows_error("Cannot seek ZIP file", path);
    }

    return static_cast<std::uint64_t>(result.QuadPart);
}

inline std::uint32_t read_zip_bytes(const File &file, const fs::path &path, std::span<unsigned char> bytes)
{
    DWORD count = 0;
    if (!ReadFile(file.get(), bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr))
    {
        windows_error("Cannot read ZIP data", path);
    }

    return count;
}

inline void discard_open_file(const File &file) noexcept
{
    FILE_DISPOSITION_INFO remove{TRUE};
    SetFileInformationByHandle(file.get(), FileDispositionInfo, &remove, sizeof(remove));
}

inline void rename_open_file_exclusive(const File &file, const fs::path &destination)
{
    const auto target = platform::native_path_for_io(destination).native();
    const auto bytes = target.size() * sizeof(wchar_t);
    std::vector<unsigned char> storage(sizeof(FILE_RENAME_INFO) + bytes);
    auto *rename = reinterpret_cast<FILE_RENAME_INFO *>(storage.data());
    rename->ReplaceIfExists = FALSE;
    rename->RootDirectory = nullptr;
    rename->FileNameLength = static_cast<DWORD>(bytes);
    std::memcpy(rename->FileName, target.data(), bytes);

    if (!SetFileInformationByHandle(file.get(), FileRenameInfo, rename, static_cast<DWORD>(storage.size())))
    {
        windows_error("Cannot commit ZIP export without replacement", destination);
    }
}

inline std::uint32_t read_bytes(const File &file, const fs::path &path, std::span<unsigned char> bytes)
{
    DWORD count = 0;
    if (!ReadFile(file.get(), bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr))
    {
        windows_error("Cannot read artifact data", path);
    }

    return count;
}

inline void write_bytes(const File &file, const void *data, DWORD count, const fs::path &path)
{
    DWORD written = 0;
    if (!WriteFile(file.get(), data, count, &written, nullptr) || written != count)
    {
        throw std::runtime_error("Incomplete artifact write: " + generic_path_utf8(path));
    }
}

inline void flush_file(const File &file, const fs::path &path)
{
    if (!FlushFileBuffers(file.get()))
    {
        windows_error("Cannot flush artifact data", path);
    }
}

inline std::array<std::uint32_t, 3> file_identity(const File &file, const fs::path &path)
{
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file.get(), &info))
    {
        windows_error("Cannot identify artifact file", path);
    }

    return {info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow};
}

inline bool try_lock(const File &file)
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

inline void require_exclusion(const fs::path &path)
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

inline void rename_exclusive(const fs::path &from, const fs::path &to)
{
    if (const auto error =
            platform::move_file(platform::native_path_for_io(from), platform::native_path_for_io(to), false))
    {
        throw fs::filesystem_error("Exclusive atomic artifact rename failed", to, error);
    }
}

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

    std::array<unsigned char, 32> finish()
    {
        std::array<unsigned char, 32> digest{};
        if (BCryptFinishHash(handle, digest.data(), static_cast<ULONG>(digest.size()), 0) != 0)
        {
            throw std::runtime_error("Cannot finish SHA-256 digest");
        }

        return digest;
    }

  private:
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE handle = nullptr;
};

inline void write_document(const fs::path &path, std::string_view text)
{
    const File file(path, GENERIC_WRITE, 0, CREATE_NEW);
    write_bytes(file, text.data(), static_cast<DWORD>(text.size()), path);
    flush_file(file, path);
}

inline std::string read_document(const fs::path &path, size_t limit)
{
    const File file(path, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    std::string text(limit + 1, '\0');
    DWORD count = 0;
    if (!ReadFile(file.get(), text.data(), static_cast<DWORD>(text.size()), &count, nullptr) || count > limit)
    {
        throw std::runtime_error("Cannot read artifact document: " + generic_path_utf8(path));
    }

    text.resize(count);
    return text;
}

} // namespace dh::platform::windows_files
#endif
