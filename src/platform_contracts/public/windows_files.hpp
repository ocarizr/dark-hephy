#pragma once

#ifdef _WIN32
#include <platform_contracts/effects.hpp>
#include <platform_contracts/publication_paths.hpp>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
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

inline Error path_error(ErrorCode category, std::string_view operation, const fs::path &path)
{
    auto display = generic_path_to_utf8(path);
    if (auto *error = display.error_if())
    {
        return {category, std::string(operation) + ": " + std::move(error->message)};
    }

    return {category, std::string(operation) + ": " + *display.value_if()};
}

inline Error windows_error(std::string_view operation, const fs::path &path, DWORD status = GetLastError())
{
    auto error = path_error(ErrorCode::IoFailure, operation, path);
    error.message += " (Windows error " + std::to_string(status) + ")";
    return error;
}

struct CloseFile
{
    void operator()(void *handle) const
    {
        CloseHandle(handle);
    }
};

using Handle = std::unique_ptr<void, CloseFile>;

inline Handle own_handle(HANDLE handle)
{
    return Handle(handle == INVALID_HANDLE_VALUE ? nullptr : handle);
}

class DirectoryPins
{
  public:
    static auto open(const fs::path &root, void (*validate_component)(std::string_view), bool create = true);

    Result<void> pin(const fs::path &directory)
    {
        auto handle =
            own_handle(CreateFileW(platform::native_path_for_io(directory).c_str(), FILE_READ_ATTRIBUTES,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                   FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        if (!handle)
        {
            return Result<void>::failure(windows_error("Cannot pin artifact directory", directory));
        }

        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(handle.get(), &info))
        {
            return Result<void>::failure(windows_error("Cannot inspect artifact directory", directory));
        }

        if (!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
            (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
        {
            return Result<void>::failure(
                path_error(ErrorCode::InvalidInput, "Unsafe artifact directory", directory));
        }

        handles_.push_back(std::move(handle));
        return Result<void>::success();
    }

  private:
    std::vector<Handle> handles_;
};

inline Result<void> validate_directory_component(const fs::path &component,
                                                 void (*validate)(std::string_view))
{
    if (!validate)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidState, "Missing artifact directory component validator"});
    }

    auto name = generic_path_to_utf8(component);
    if (auto *error = name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    // CPP-11 Artifacts still supplies a throwing path-component validator.
    try
    {
        validate(*name.value_if());
    }
    catch (const std::invalid_argument &error)
    {
        return Result<void>::failure({ErrorCode::InvalidInput, error.what()});
    }

    return Result<void>::success();
}

inline Result<void> ensure_directory(const fs::path &path)
{
    auto kind = inspect_path(path);
    if (auto *error = kind.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*kind.value_if() == PathKind::Missing)
    {
        std::error_code status;
        fs::create_directory(path, status);
        if (status)
        {
            return Result<void>::failure(path_error(ErrorCode::IoFailure, status.message(), path));
        }
    }

    return Result<void>::success();
}

inline auto DirectoryPins::open(const fs::path &root, void (*validate_component)(std::string_view),
                                bool create)
{
    DirectoryPins pins;
    auto current = root.root_path();
    for (const auto &component : root.relative_path())
    {
        auto validated = validate_directory_component(component, validate_component);
        if (auto *error = validated.error_if())
        {
            return Result<DirectoryPins>::failure(std::move(*error));
        }

        current /= component;
        if (create && !is_share_root(current))
        {
            auto ready = ensure_directory(current);
            if (auto *error = ready.error_if())
            {
                return Result<DirectoryPins>::failure(std::move(*error));
            }
        }

        auto pinned = pins.pin(current);
        if (auto *error = pinned.error_if())
        {
            return Result<DirectoryPins>::failure(std::move(*error));
        }
    }

    return Result<DirectoryPins>::success(std::move(pins));
}

class File
{
  public:
    static auto open(const fs::path &path, DWORD access, DWORD sharing, DWORD disposition);

    HANDLE get() const
    {
        return handle_.get();
    }

  private:
    explicit File(Handle handle) : handle_(std::move(handle))
    {
    }

    Handle handle_;
};

inline auto File::open(const fs::path &path, DWORD access, DWORD sharing, DWORD disposition)
{
    auto handle = own_handle(CreateFileW(platform::native_path_for_io(path).c_str(), access, sharing, nullptr,
                                         disposition, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!handle)
    {
        return Result<File>::failure(windows_error("Cannot open artifact file", path));
    }

    BY_HANDLE_FILE_INFORMATION info{};
    if (GetFileType(handle.get()) != FILE_TYPE_DISK || !GetFileInformationByHandle(handle.get(), &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) ||
        info.nNumberOfLinks != 1)
    {
        return Result<File>::failure(
            path_error(ErrorCode::InvalidInput, "Unsafe artifact file or hard link", path));
    }

    return Result<File>::success(File(std::move(handle)));
}

inline Result<std::uint64_t> file_position(const File &file, const fs::path &path,
                                           std::optional<std::uint64_t> offset = {})
{
    LARGE_INTEGER result{};
    const auto distance = offset.value_or(0);
    if (distance > static_cast<std::uint64_t>(std::numeric_limits<LONGLONG>::max()))
    {
        return Result<std::uint64_t>::failure(
            path_error(ErrorCode::InvalidInput, "Cannot seek ZIP file", path));
    }

    if (!SetFilePointerEx(file.get(), LARGE_INTEGER{.QuadPart = static_cast<LONGLONG>(distance)}, &result,
                          offset ? FILE_BEGIN : FILE_CURRENT))
    {
        return Result<std::uint64_t>::failure(windows_error("Cannot seek ZIP file", path));
    }

    return Result<std::uint64_t>::success(static_cast<std::uint64_t>(result.QuadPart));
}

inline Result<std::uint32_t> read_bytes(const File &file, const fs::path &path,
                                        std::span<unsigned char> bytes,
                                        std::string_view operation = "Cannot read artifact data")
{
    if (bytes.size() > std::numeric_limits<DWORD>::max())
    {
        return Result<std::uint32_t>::failure(path_error(ErrorCode::InvalidInput, operation, path));
    }

    DWORD count = 0;
    if (!ReadFile(file.get(), bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr))
    {
        return Result<std::uint32_t>::failure(windows_error(operation, path));
    }

    return Result<std::uint32_t>::success(count);
}

inline Result<std::uint32_t> read_zip_bytes(const File &file, const fs::path &path,
                                            std::span<unsigned char> bytes)
{
    return read_bytes(file, path, bytes, "Cannot read ZIP data");
}

inline void discard_open_file(const File &file) noexcept
{
    FILE_DISPOSITION_INFO remove{TRUE};
    SetFileInformationByHandle(file.get(), FileDispositionInfo, &remove, sizeof(remove));
}

inline Result<void> rename_open_file_exclusive(const File &file, const fs::path &destination)
{
    const auto target = platform::native_path_for_io(destination).native();
    if (target.size() > (std::numeric_limits<DWORD>::max() - sizeof(FILE_RENAME_INFO)) / sizeof(wchar_t))
    {
        return Result<void>::failure(
            path_error(ErrorCode::InvalidInput, "Cannot commit ZIP export without replacement", destination));
    }

    const auto bytes = target.size() * sizeof(wchar_t);
    std::vector<unsigned char> storage(sizeof(FILE_RENAME_INFO) + bytes);
    auto *rename = reinterpret_cast<FILE_RENAME_INFO *>(storage.data());
    rename->ReplaceIfExists = FALSE;
    rename->RootDirectory = nullptr;
    rename->FileNameLength = static_cast<DWORD>(bytes);
    std::memcpy(rename->FileName, target.data(), bytes);
    if (!SetFileInformationByHandle(file.get(), FileRenameInfo, rename, static_cast<DWORD>(storage.size())))
    {
        return Result<void>::failure(
            windows_error("Cannot commit ZIP export without replacement", destination));
    }

    return Result<void>::success();
}

inline Result<void> write_bytes(const File &file, const void *data, DWORD count, const fs::path &path)
{
    DWORD written = 0;
    if (!WriteFile(file.get(), data, count, &written, nullptr))
    {
        return Result<void>::failure(windows_error("Cannot write artifact data", path));
    }

    if (written != count)
    {
        return Result<void>::failure(path_error(ErrorCode::IoFailure, "Incomplete artifact write", path));
    }

    return Result<void>::success();
}

inline Result<void> flush_file(const File &file, const fs::path &path)
{
    if (!FlushFileBuffers(file.get()))
    {
        return Result<void>::failure(windows_error("Cannot flush artifact data", path));
    }

    return Result<void>::success();
}

inline Result<std::array<std::uint32_t, 3>> file_identity(const File &file, const fs::path &path)
{
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file.get(), &info))
    {
        return Result<std::array<std::uint32_t, 3>>::failure(
            windows_error("Cannot identify artifact file", path));
    }

    return Result<std::array<std::uint32_t, 3>>::success(
        std::array<std::uint32_t, 3>{info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow});
}

inline Result<bool> try_lock(const File &file)
{
    OVERLAPPED offset{};
    if (LockFileEx(file.get(), LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &offset))
    {
        return Result<bool>::success(true);
    }

    const auto error = GetLastError();
    if (error != ERROR_LOCK_VIOLATION)
    {
        return Result<bool>::failure({ErrorCode::IoFailure, "Artifact store locking failed (Windows error " +
                                                                std::to_string(error) + ")"});
    }

    return Result<bool>::success(false);
}

inline Result<void> require_exclusion(const fs::path &path)
{
    constexpr auto sharing = FILE_SHARE_READ | FILE_SHARE_WRITE;
    auto contender = File::open(path, GENERIC_READ | GENERIC_WRITE, sharing, OPEN_EXISTING);
    if (auto *error = contender.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    // The caller already holds the lock through a distinct open file handle.
    auto locked = try_lock(*contender.value_if());
    if (auto *error = locked.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*locked.value_if())
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Destination does not enforce exclusive artifact locks"});
    }

    return Result<void>::success();
}

inline Result<void> wait_for_lock(const File &file, const std::function<void()> &checkpoint)
{
    const auto deadline = platform::MonotonicClock::now() + lock_timeout;
    for (;;)
    {
        auto acquired = try_lock(file);
        if (auto *error = acquired.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*acquired.value_if())
        {
            return Result<void>::success();
        }

        if (checkpoint)
        {
            // CPP-11 storage providers still supply throwing checkpoints.
            try
            {
                checkpoint();
            }
            catch (const std::runtime_error &error)
            {
                return Result<void>::failure({ErrorCode::DependencyFailure, error.what()});
            }
        }

        if (platform::MonotonicClock::now() >= deadline)
        {
            return Result<void>::failure(
                {ErrorCode::Unavailable, "Timed out waiting for the artifact store lock"});
        }

        std::this_thread::sleep_for(lock_poll_interval);
    }
}

inline Result<File> lock_store(const fs::path &path, const std::function<void()> &checkpoint)
{
    auto file =
        File::open(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, OPEN_ALWAYS);
    if (!file)
    {
        return file;
    }

    auto locked = wait_for_lock(*file.value_if(), checkpoint);
    if (auto *error = locked.error_if())
    {
        return Result<File>::failure(std::move(*error));
    }

    auto exclusive = require_exclusion(path);
    if (auto *error = exclusive.error_if())
    {
        return Result<File>::failure(std::move(*error));
    }

    return file;
}

inline Result<void> rename_exclusive(const fs::path &from, const fs::path &to)
{
    if (const auto error =
            platform::move_file(platform::native_path_for_io(from), platform::native_path_for_io(to), false))
    {
        return Result<void>::failure(path_error(
            ErrorCode::IoFailure, "Exclusive atomic artifact rename failed: " + error.message(), to));
    }

    return Result<void>::success();
}

struct CloseAlgorithm
{
    void operator()(void *algorithm) const
    {
        BCryptCloseAlgorithmProvider(algorithm, 0);
    }
};

struct CloseHash
{
    void operator()(void *hash) const
    {
        BCryptDestroyHash(hash);
    }
};

class Sha256
{
  public:
    static auto create();

    Result<void> add(std::span<const unsigned char> bytes)
    {
        if (bytes.size() > std::numeric_limits<ULONG>::max())
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "Artifact hash input exceeds the native limit"});
        }

        const auto status = BCryptHashData(hash_.get(), const_cast<unsigned char *>(bytes.data()),
                                           static_cast<ULONG>(bytes.size()), 0);
        if (status != 0)
        {
            return Result<void>::failure({ErrorCode::IoFailure, "Cannot hash artifact data (NTSTATUS " +
                                                                    std::to_string(status) + ")"});
        }

        return Result<void>::success();
    }

    Result<std::array<unsigned char, 32>> finish()
    {
        std::array<unsigned char, 32> digest{};
        const auto status =
            BCryptFinishHash(hash_.get(), digest.data(), static_cast<ULONG>(digest.size()), 0);
        if (status != 0)
        {
            return Result<std::array<unsigned char, 32>>::failure(
                {ErrorCode::IoFailure,
                 "Cannot finish SHA-256 digest (NTSTATUS " + std::to_string(status) + ")"});
        }

        return Result<std::array<unsigned char, 32>>::success(std::move(digest));
    }

  private:
    std::unique_ptr<void, CloseAlgorithm> algorithm_;
    std::unique_ptr<void, CloseHash> hash_;
};

inline auto Sha256::create()
{
    BCRYPT_ALG_HANDLE algorithm{};
    const auto opened = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
    if (opened != 0)
    {
        return Result<Sha256>::failure(
            {ErrorCode::IoFailure, "Cannot open SHA-256 provider (NTSTATUS " + std::to_string(opened) + ")"});
    }

    Sha256 result;
    result.algorithm_.reset(algorithm);
    BCRYPT_HASH_HANDLE handle{};
    const auto created = BCryptCreateHash(result.algorithm_.get(), &handle, nullptr, 0, nullptr, 0, 0);
    if (created != 0)
    {
        return Result<Sha256>::failure({ErrorCode::IoFailure, "Cannot create SHA-256 digest (NTSTATUS " +
                                                                  std::to_string(created) + ")"});
    }

    result.hash_.reset(handle);
    return Result<Sha256>::success(std::move(result));
}

inline Result<void> write_document(const fs::path &path, std::string_view text)
{
    if (text.size() > std::numeric_limits<DWORD>::max())
    {
        return Result<void>::failure(
            path_error(ErrorCode::InvalidInput, "Cannot write artifact document", path));
    }

    auto file = File::open(path, GENERIC_WRITE, 0, CREATE_NEW);
    if (auto *error = file.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto written = write_bytes(*file.value_if(), text.data(), static_cast<DWORD>(text.size()), path);
    if (!written)
    {
        return written;
    }

    return flush_file(*file.value_if(), path);
}

inline Result<std::string> read_document(const fs::path &path, size_t limit)
{
    if (limit >= std::numeric_limits<DWORD>::max())
    {
        return Result<std::string>::failure(
            path_error(ErrorCode::InvalidInput, "Cannot read artifact document", path));
    }

    auto file = File::open(path, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    if (auto *error = file.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    std::string text(limit + 1, '\0');
    DWORD count = 0;
    if (!ReadFile(file.value_if()->get(), text.data(), static_cast<DWORD>(text.size()), &count, nullptr))
    {
        return Result<std::string>::failure(windows_error("Cannot read artifact document", path));
    }

    if (count > limit)
    {
        return Result<std::string>::failure(
            path_error(ErrorCode::IoFailure, "Cannot read artifact document", path));
    }

    text.resize(count);
    return Result<std::string>::success(std::move(text));
}
} // namespace dh::platform::windows_files
#endif
