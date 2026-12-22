#include "provisioning_machine_security_windows.hpp"
#include <bcrypt.h>
#include <darkhephy/artifacts/artifacts.hpp>
#include <darkhephy/platform_contracts/legacy/paths.hpp>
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
    void open(const fs::path &path, bool directory, bool protected_input)
    {
        const DWORD access =
            FILE_READ_ATTRIBUTES | (protected_input ? READ_CONTROL : 0) | (directory ? 0 : GENERIC_READ);
        auto handle =
            file_handle(CreateFileW(path.c_str(), access, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr),
                        "Cannot lock a managed input for read-only access");
        std::wstring canonical(32768, L'\0');
        const auto size = GetFinalPathNameByHandleW(
            handle.get(), canonical.data(), static_cast<DWORD>(canonical.size()), FILE_NAME_NORMALIZED);
        if (!size || size >= canonical.size())
        {
            win_error("Cannot resolve a managed input to its local volume path");
        }

        canonical.resize(size);
        auto normalized = path;
        const auto expected = L"\\\\?\\" + normalized.make_preferred().wstring();
        if (CompareStringOrdinal(canonical.c_str(), -1, expected.c_str(), -1, TRUE) != CSTR_EQUAL)
        {
            throw Error(Failure::Integrity, "Use the physical local path for managed inputs");
        }

        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(handle.get(), &info))
        {
            win_error("Cannot inspect a locked managed input");
        }

        const bool is_directory = (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (directory != is_directory || (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
            (!directory && info.nNumberOfLinks != 1))
        {
            throw Error(Failure::Integrity,
                        "Managed inputs must use ordinary directories and singly linked files");
        }

        if (protected_input)
        {
            constexpr DWORD writes = GENERIC_ALL | GENERIC_WRITE | WRITE_DAC | WRITE_OWNER | DELETE |
                                     FILE_WRITE_DATA | FILE_APPEND_DATA | FILE_WRITE_ATTRIBUTES |
                                     FILE_WRITE_EA | FILE_DELETE_CHILD;
            verify_acl(handle.get(), SE_FILE_OBJECT, writes);
        }

        handles.push_back(std::move(handle));
    }

    void lock_parents(const fs::path &path)
    {
        if (!path.is_absolute() || path != path.lexically_normal() || path.root_name().native().size() != 2 ||
            path.root_name().native().back() != L':' || path.relative_path().empty())
        {
            throw Error(Failure::Denied, "Use an absolute, normalized local drive path for managed inputs");
        }

        const auto root = path.root_path();
        wchar_t format[16]{};
        if (GetDriveTypeW(root.c_str()) != DRIVE_FIXED ||
            !GetVolumeInformationW(root.c_str(), nullptr, 0, nullptr, nullptr, nullptr, format,
                                   static_cast<DWORD>(std::size(format))) ||
            std::wstring_view(format) != L"NTFS")
        {
            throw Error(Failure::Denied, "Use a fixed local NTFS drive for managed inputs");
        }

        auto current = root;
        for (const auto &part : path.parent_path().relative_path())
        {
            artifacts::validate_path_component(path_utf8(part));
            current /= part;
            open(current, true, true);
        }

        if (current == root)
        {
            throw Error(Failure::Denied, "Keep managed inputs in a protected directory below the drive root");
        }

        artifacts::validate_path_component(path_utf8(path.filename()));
    }

    void lock_layout(const fs::path &executable, const Cancellation &stop)
    {
        lock_parents(executable);
        size_t count = 0;
        for (const auto &entry : fs::recursive_directory_iterator(executable.parent_path()))
        {
            detail::check_cancellation(stop);
            if (++count > max_layout_entries)
            {
                throw Error(Failure::Unavailable, "The managed installer layout exceeds 8192 entries");
            }

            artifacts::validate_path_component(path_utf8(entry.path().filename()));
            open(entry.path(), entry.is_directory(), true);
        }
    }

  private:
    std::vector<Handle> handles;
};

class InstallerScratch
{
  public:
    explicit InstallerScratch(const fs::path &parent)
    {
        unsigned long long random{};
        if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&random), sizeof random,
                            BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        {
            throw Error(Failure::Unavailable, "Cannot generate a private installer scratch name");
        }

        path = parent / (L".darkhephy-installer-" + std::to_wstring(random));
        const auto descriptor = administrator_descriptor();
        SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), descriptor.get(), FALSE};
        if (!CreateDirectoryW(path.c_str(), &attributes))
        {
            win_error("Cannot create private managed installer scratch");
        }
    }

    ~InstallerScratch()
    {
        std::error_code error;
        fs::remove_all(path, error);
    }

    fs::path path;
};

} // namespace

void detail::with_locked_machine_layout(const fs::path &file, const Cancellation &stop,
                                        const std::function<void()> &work)
{
    LockedInputs inputs;
    inputs.lock_layout(file, stop);
    work();
}

void detail::with_installer_scratch(const fs::path &parent, const std::function<void(const fs::path &)> &work)
{
    const InstallerScratch scratch(parent);
    work(scratch.path);
}

std::string read_machine_install_profile(const fs::path &path)
{
    LockedInputs inputs;
    inputs.lock_parents(path);
    inputs.open(path, false, true);
    const auto size = fs::file_size(path);
    if (size > max_profile_size)
    {
        throw Error(Failure::Denied, "The managed operator profile exceeds 1 MiB");
    }

    std::ifstream file(path, std::ios::binary);
    std::string text(static_cast<size_t>(size), '\0');
    if (!file.read(text.data(), static_cast<std::streamsize>(text.size())))
    {
        throw Error(Failure::Unavailable, "Cannot read the protected managed operator profile");
    }

    return text;
}
} // namespace dh::provisioning
