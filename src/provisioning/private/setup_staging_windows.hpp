#pragma once

#include "setup_internals.hpp"
#include <utility>
#include <vector>
#include <windows.h>

namespace dh::provisioning::detail
{
namespace fs = std::filesystem;

inline dh::Error windows_error(std::string_view message, const fs::path &path, DWORD error = GetLastError())
{
    return detail::staging_error(message, path,
                                 std::error_code(static_cast<int>(error), std::system_category()));
}

class Handle
{
  public:
    explicit Handle(HANDLE value) : value(value)
    {
    }

    ~Handle()
    {
        if (value != INVALID_HANDLE_VALUE)
        {
            CloseHandle(value);
        }
    }

    Handle(Handle &&other) noexcept : value(std::exchange(other.value, INVALID_HANDLE_VALUE))
    {
    }

    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;

    HANDLE get() const
    {
        return value;
    }

  private:
    HANDLE value;
};

class DirectoryPins
{
  public:
    Result<void> pin(const fs::path &path, bool create_leaf = false)
    {
        auto current = path.root_path();
        for (const auto &component : path.relative_path())
        {
            current /= component;
            if (create_leaf && current == path)
            {
                std::error_code status;
                fs::create_directory(current, status);
                if (status)
                {
                    return Result<void>::failure(
                        detail::staging_error("Cannot create provisioning directory", current, status));
                }
            }

            Handle handle(CreateFileW(current.c_str(), FILE_READ_ATTRIBUTES,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                      FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
            if (handle.get() == INVALID_HANDLE_VALUE)
            {
                return Result<void>::failure(windows_error("Cannot pin provisioning directory", current));
            }

            BY_HANDLE_FILE_INFORMATION info{};
            if (!GetFileInformationByHandle(handle.get(), &info) ||
                !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
                (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
            {
                return Result<void>::failure({ErrorCode::Unavailable, "Unsafe provisioning directory"});
            }

            directories.push_back(std::move(handle));
        }

        return Result<void>::success();
    }

  private:
    std::vector<Handle> directories;
};

Result<void> stage_directory(const fs::path &source, const fs::path &installation, const Cancellation &stop);
} // namespace dh::provisioning::detail
