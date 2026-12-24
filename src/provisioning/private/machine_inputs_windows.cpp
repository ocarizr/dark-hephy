#include "machine_security_windows.hpp"
#include <artifacts/publication_compatibility.hpp>
#include <bcrypt.h>
#include <fstream>

#pragma comment(lib, "bcrypt.lib")

namespace dh::provisioning
{
namespace fs = std::filesystem;

namespace
{
using namespace detail::windows;
constexpr size_t max_layout_entries = 8192;
constexpr size_t max_profile_size = 1024 * 1024;

class LockedInputs
{
  public:
    Result<void> open(const fs::path &path, bool directory, bool protected_input)
    {
        const DWORD access =
            FILE_READ_ATTRIBUTES | (protected_input ? READ_CONTROL : 0) | (directory ? 0 : GENERIC_READ);
        auto handle_result =
            file_handle(CreateFileW(path.c_str(), access, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr),
                        "Cannot lock a managed input for read-only access");
        if (auto *error = handle_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &handle = *handle_result.value_if();
        std::wstring canonical(32768, L'\0');
        const auto size = GetFinalPathNameByHandleW(
            handle.get(), canonical.data(), static_cast<DWORD>(canonical.size()), FILE_NAME_NORMALIZED);
        if (!size || size >= canonical.size())
        {
            return Result<void>::failure(
                win_error("Cannot resolve a managed input to its local volume path"));
        }

        canonical.resize(size);
        auto normalized = path;
        const auto expected = L"\\\\?\\" + normalized.make_preferred().native();
        if (CompareStringOrdinal(canonical.c_str(), -1, expected.c_str(), -1, TRUE) != CSTR_EQUAL)
        {
            return Result<void>::failure(
                {error_code(Failure::Integrity), "Use the physical local path for managed inputs"});
        }

        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(handle.get(), &info))
        {
            return Result<void>::failure(win_error("Cannot inspect a locked managed input"));
        }

        const bool is_directory = (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (directory != is_directory || (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
            (!directory && info.nNumberOfLinks != 1))
        {
            return Result<void>::failure(
                {error_code(Failure::Integrity),
                 "Managed inputs must use ordinary directories and singly linked files"});
        }

        if (protected_input)
        {
            constexpr DWORD writes = GENERIC_ALL | GENERIC_WRITE | WRITE_DAC | WRITE_OWNER | DELETE |
                                     FILE_WRITE_DATA | FILE_APPEND_DATA | FILE_WRITE_ATTRIBUTES |
                                     FILE_WRITE_EA | FILE_DELETE_CHILD;
            auto acl_result = verify_acl(handle.get(), SE_FILE_OBJECT, writes);
            if (auto *error = acl_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        handles.push_back(std::move(*handle_result.value_if()));
        return Result<void>::success();
    }

    Result<void> lock_parents(const fs::path &path)
    {
        if (!path.is_absolute() || path != path.lexically_normal() || path.root_name().native().size() != 2 ||
            path.root_name().native().back() != L':' || path.relative_path().empty())
        {
            return Result<void>::failure({error_code(Failure::Denied),
                                          "Use an absolute, normalized local drive path for managed inputs"});
        }

        const auto root = path.root_path();
        wchar_t format[16]{};
        if (GetDriveTypeW(root.c_str()) != DRIVE_FIXED ||
            !GetVolumeInformationW(root.c_str(), nullptr, 0, nullptr, nullptr, nullptr, format,
                                   static_cast<DWORD>(std::size(format))) ||
            std::wstring_view(format) != L"NTFS")
        {
            return Result<void>::failure(
                {error_code(Failure::Denied), "Use a fixed local NTFS drive for managed inputs"});
        }

        auto current = root;
        for (const auto &part : path.parent_path().relative_path())
        {
            auto component_result = detail::validate_payload_component(part);
            if (auto *error = component_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            current /= part;
            auto opened_result = open(current, true, true);
            if (auto *error = opened_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        if (current == root)
        {
            return Result<void>::failure(
                {error_code(Failure::Denied),
                 "Keep managed inputs in a protected directory below the drive root"});
        }

        return detail::validate_payload_component(path.filename());
    }

    Result<void> lock_layout(const fs::path &executable, const Cancellation &stop)
    {
        auto parents_result = lock_parents(executable);
        if (auto *error = parents_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        size_t count = 0;
        const auto directory = executable.parent_path();
        std::error_code status;
        for (fs::recursive_directory_iterator it(directory, status), end; !status && it != end;
             it.increment(status))
        {
            auto active_result = detail::check_cancellation(stop);
            if (auto *error = active_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            if (++count > max_layout_entries)
            {
                return Result<void>::failure(
                    {error_code(Failure::Unavailable), "The managed installer layout exceeds 8192 entries"});
            }

            auto component_result = detail::validate_payload_component(it->path().filename());
            if (auto *error = component_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            const bool directory_entry = it->is_directory(status);
            if (status)
            {
                return Result<void>::failure(
                    detail::staging_error("Cannot inspect managed input", it->path(), status));
            }

            auto opened_result = open(it->path(), directory_entry, true);
            if (auto *error = opened_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        if (status)
        {
            return Result<void>::failure(
                detail::staging_error("Cannot enumerate managed inputs", directory, status));
        }

        return Result<void>::success();
    }

  private:
    std::vector<Handle> handles;
};

Result<fs::path> reserve_scratch(const fs::path &parent)
{
    unsigned long long random{};
    const auto generated = BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&random), sizeof random,
                                           BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (generated != 0)
    {
        return Result<fs::path>::failure(
            {ErrorCode::Unavailable, "Cannot generate a private installer scratch name (NT status " +
                                         std::to_string(generated) + ")"});
    }

    auto path = parent / (L".darkhephy-installer-" + std::to_wstring(random));
    auto descriptor_result = administrator_descriptor();
    if (auto *error = descriptor_result.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto &descriptor = *descriptor_result.value_if();

    SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), descriptor.get(), FALSE};
    if (!CreateDirectoryW(path.c_str(), &attributes))
    {
        return Result<fs::path>::failure(win_error("Cannot create private managed installer scratch"));
    }

    return Result<fs::path>::success(std::move(path));
}

} // namespace

Result<void> detail::with_locked_machine_layout(const fs::path &file, const Cancellation &stop,
                                                const std::function<Result<void>()> &work)
{
    LockedInputs inputs;
    auto locked_result = inputs.lock_layout(file, stop);
    if (auto *error = locked_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return work();
}

Result<void> detail::with_installer_scratch(const fs::path &parent,
                                            const std::function<Result<void>(const fs::path &)> &work)
{
    auto path_result = reserve_scratch(parent);
    if (auto *error = path_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &path = *path_result.value_if();

    auto result = work(path);
    std::error_code status;
    fs::remove_all(path, status);
    if (status)
    {
        auto cleanup =
            win_error("Cannot remove private managed installer scratch", static_cast<DWORD>(status.value()));
        if (auto *error = result.error_if())
        {
            error->message += "; " + cleanup.message;
        }
        else
        {
            return Result<void>::failure(std::move(cleanup));
        }
    }

    return result;
}

Result<std::string> read_machine_install_profile(const fs::path &path)
{
    LockedInputs inputs;
    auto parents_result = inputs.lock_parents(path);
    if (auto *error = parents_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto opened_result = inputs.open(path, false, true);
    if (auto *error = opened_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    std::error_code status;
    const auto size = fs::file_size(path, status);
    if (status)
    {
        return Result<std::string>::failure(
            {ErrorCode::IoFailure, "Cannot inspect the protected managed operator profile"});
    }

    if (size > max_profile_size)
    {
        return Result<std::string>::failure(
            {ErrorCode::InvalidInput, "The managed operator profile exceeds 1 MiB"});
    }

    std::ifstream file(path, std::ios::binary);
    std::string text(static_cast<size_t>(size), '\0');
    if (!file.read(text.data(), static_cast<std::streamsize>(text.size())))
    {
        return Result<std::string>::failure(
            {ErrorCode::IoFailure, "Cannot read the protected managed operator profile"});
    }

    return Result<std::string>::success(std::move(text));
}
} // namespace dh::provisioning
