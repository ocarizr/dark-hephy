#if defined(_WIN32) && defined(_M_X64)
#include "artifacts.hpp"
#include "dependency_inspection.hpp"
#include "paths.hpp"
#include "provisioning_detail.hpp"
#define NOMINMAX
#include <aclapi.h>
#include <array>
#include <bcrypt.h>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <sddl.h>
#include <shlobj.h>
#include <windows.h>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "shell32.lib")

namespace dh::provisioning
{
namespace fs = std::filesystem;

namespace
{
constexpr auto machine_timeout = std::chrono::minutes(45);
constexpr auto stop_timeout = std::chrono::seconds(10);
constexpr DWORD poll_ms = 50;
constexpr DWORD process_failure = 1;
constexpr size_t max_diagnostics = 8192;
constexpr size_t max_layout_entries = 8192;
constexpr size_t max_profile_size = 1024 * 1024;
constexpr wchar_t install_mutex_name[] = L"Global\\DarkHephy.ManagedMachineInstall.v1";
constexpr wchar_t administrator_security[] = L"O:BAG:BAD:P(A;OICI;GA;;;SY)(A;OICI;GA;;;BA)";
constexpr wchar_t recovery_key[] = L"SOFTWARE\\DarkHephy.ManagedMachine.v1";
constexpr wchar_t recovery_value[] = L"Recovery";
constexpr wchar_t recovery_security[] = L"O:BAG:BAD:P(A;;KA;;;SY)(A;;KA;;;BA)(A;;KR;;;AU)";

struct CloseHandleDeleter
{
    void operator()(HANDLE value) const
    {
        CloseHandle(value);
    }
};

using Handle = std::unique_ptr<void, CloseHandleDeleter>;

struct FreeLocal
{
    void operator()(void *value) const
    {
        LocalFree(value);
    }
};

using Local = std::unique_ptr<void, FreeLocal>;

[[noreturn]] void win_error(std::string_view operation, DWORD code = GetLastError())
{
    throw Error(Failure::Unavailable,
                std::string(operation) + " (Windows error " + std::to_string(code) + ")");
}

Handle file_handle(HANDLE value, std::string_view operation)
{
    if (value == INVALID_HANDLE_VALUE)
    {
        win_error(operation);
    }

    return Handle(value);
}

Local administrator_descriptor()
{
    PSECURITY_DESCRIPTOR descriptor{};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(administrator_security, SDDL_REVISION_1,
                                                              &descriptor, nullptr))
    {
        win_error("Cannot create the administrator security descriptor");
    }

    return Local(descriptor);
}

bool trusted_sid(PSID sid)
{
    return sid &&
           (IsWellKnownSid(sid, WinLocalSystemSid) || IsWellKnownSid(sid, WinBuiltinAdministratorsSid));
}

void verify_acl(HANDLE handle, SE_OBJECT_TYPE type, DWORD writes)
{
    PSID owner{};
    PACL dacl{};
    PSECURITY_DESCRIPTOR descriptor{};
    const auto result = GetSecurityInfo(handle, type, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                                        &owner, nullptr, &dacl, nullptr, &descriptor);
    const Local allocation(descriptor);
    if (result != ERROR_SUCCESS)
    {
        win_error("Cannot inspect the managed input ACL", result);
    }

    if (!dacl || !trusted_sid(owner))
    {
        throw Error(Failure::Denied,
                    "Managed inputs must be owned by Administrators or SYSTEM and have a DACL");
    }

    for (DWORD index = 0; index < dacl->AceCount; ++index)
    {
        void *entry{};
        if (!GetAce(dacl, index, &entry))
        {
            win_error("Cannot read a managed input access entry");
        }

        const auto &header = *static_cast<const ACE_HEADER *>(entry);
        if ((header.AceFlags & INHERIT_ONLY_ACE) || header.AceType == ACCESS_DENIED_ACE_TYPE)
        {
            continue;
        }

        if (header.AceType == ACCESS_ALLOWED_ACE_TYPE)
        {
            auto &allow = *static_cast<ACCESS_ALLOWED_ACE *>(entry);
            if (!(allow.Mask & writes) || trusted_sid(&allow.SidStart))
            {
                continue;
            }
        }

        throw Error(Failure::Denied, "Only Administrators and SYSTEM may modify managed inputs");
    }
}

class MachineLock
{
  public:
    MachineLock(const wchar_t *name, bool protected_lock, const Cancellation &stop)
    {
        const auto descriptor = protected_lock ? administrator_descriptor() : Local{};
        SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), descriptor.get(), FALSE};
        mutex.reset(CreateMutexW(protected_lock ? &attributes : nullptr, FALSE, name));
        if (!mutex)
        {
            win_error("Cannot open the managed installation lock");
        }

        if (protected_lock)
        {
            verify_acl(mutex.get(), SE_KERNEL_OBJECT,
                       WRITE_OWNER | WRITE_DAC | DELETE | GENERIC_ALL | GENERIC_WRITE | MUTEX_MODIFY_STATE);
        }

        for (;;)
        {
            detail::check_cancellation(stop);
            const auto wait = WaitForSingleObject(mutex.get(), poll_ms);
            if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED)
            {
                return;
            }

            if (wait != WAIT_TIMEOUT)
            {
                win_error("Cannot wait for the managed installation lock");
            }
        }
    }

    ~MachineLock()
    {
        ReleaseMutex(mutex.get());
    }

  private:
    Handle mutex;
};

constexpr unsigned component_bit(MachineComponent component)
{
    return 1u << static_cast<unsigned>(component);
}

constexpr unsigned supported_components = component_bit(MachineComponent::Msvc) |
                                          component_bit(MachineComponent::WindowsSdk) |
                                          component_bit(MachineComponent::VcRuntime);

bool restart_exit(DWORD code)
{
    return code == ERROR_SUCCESS_REBOOT_REQUIRED || code == ERROR_SUCCESS_REBOOT_INITIATED;
}

constexpr DWORD legacy_recovery_schema = 1;
constexpr DWORD recovery_schema = 2;
constexpr std::size_t legacy_recovery_words = 8;

detail::MachineBoot windows_boot()
{
    // The loader advances KUSER_SHARED_DATA.BootId on boot attempts. The boot
    // environment GUID can survive a full Windows restart on a Hyper-V guest.
    constexpr std::uintptr_t user_shared_data = 0x7ffe0000;
    constexpr std::uintptr_t boot_id_offset = 0x2c4;
    constexpr ULONG boot_information_class = 90;
    constexpr ULONGLONG resumed_boot_flags = (1ull << 1) | (1ull << 2);

    struct BootInformation
    {
        GUID identifier;
        ULONG firmware;
        ULONGLONG flags;
    };

    using QuerySystemInformation = LONG(NTAPI *)(ULONG, void *, ULONG, ULONG *);
    const auto module = GetModuleHandleW(L"ntdll.dll");
    const auto symbol = module ? GetProcAddress(module, "NtQuerySystemInformation") : nullptr;
    const auto query = std::bit_cast<QuerySystemInformation>(symbol);
    BootInformation boot{};
    ULONG size{};
    if (!query || query(boot_information_class, &boot, sizeof boot, &size) != 0 || size != sizeof boot)
    {
        throw Error(Failure::Unavailable, "Cannot verify the Windows boot identity. Inspect the worker");
    }

    const auto id = std::bit_cast<detail::MachineBootId>(boot.identifier);
    if (id == detail::MachineBootId{})
    {
        throw Error(Failure::Unavailable, "Windows returned an empty boot identity. Inspect the worker");
    }

    const auto sequence = *reinterpret_cast<const volatile ULONG *>(user_shared_data + boot_id_offset);
    if (sequence == 0)
    {
        throw Error(Failure::Unavailable, "Windows returned an empty boot sequence. Inspect the worker");
    }

    return {id, sequence, (boot.flags & resumed_boot_flags) == 0};
}

class CloseRegistryKey
{
  public:
    void operator()(HKEY key) const
    {
        RegCloseKey(key);
    }
};

class MachineJournal
{
  public:
    explicit MachineJournal(bool write)
    {
        HKEY opened{};
        const auto rights = KEY_READ | KEY_WOW64_64KEY | (write ? KEY_SET_VALUE : 0);
        const auto result =
            RegOpenKeyExW(HKEY_LOCAL_MACHINE, recovery_key, REG_OPTION_OPEN_LINK, rights, &opened);
        if (result != ERROR_FILE_NOT_FOUND)
        {
            check_status(result, "Cannot open the managed installation recovery key");
            key.reset(opened);
            verify_key();
        }
    }

    std::optional<detail::MachineRecovery> read() const
    {
        if (!key)
        {
            return {};
        }

        detail::MachineRecoveryData data{};
        DWORD type{};
        DWORD size = sizeof data;
        const auto result = RegQueryValueExW(key.get(), recovery_value, nullptr, &type,
                                             reinterpret_cast<BYTE *>(data.data()), &size);
        if (result == ERROR_FILE_NOT_FOUND)
        {
            return {};
        }

        if (result != ERROR_MORE_DATA)
        {
            check_status(result, "Cannot read managed installation recovery state");
        }

        if (result == ERROR_MORE_DATA || type != REG_BINARY || size > sizeof data ||
            size % sizeof(data[0]) != 0)
        {
            throw Error(Failure::Integrity,
                        "Managed installation recovery state is invalid. Quarantine and inspect the worker");
        }

        return detail::decode_machine_recovery(std::span(data).first(size / sizeof(data[0])));
    }

    void save(const detail::MachineRecovery &record)
    {
        if (!key)
        {
            PSECURITY_DESCRIPTOR raw{};
            if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(recovery_security, SDDL_REVISION_1,
                                                                      &raw, nullptr))
            {
                win_error("Cannot create the managed installation recovery ACL");
            }

            const Local descriptor(raw);
            SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), descriptor.get(), FALSE};
            HKEY opened{};
            check_status(RegCreateKeyExW(HKEY_LOCAL_MACHINE, recovery_key, 0, nullptr,
                                         REG_OPTION_NON_VOLATILE, KEY_READ | KEY_SET_VALUE | KEY_WOW64_64KEY,
                                         &attributes, &opened, nullptr),
                         "Cannot create the managed installation recovery key");
            key.reset(opened);
            verify_key();
        }

        const auto &boot = record.boot;
        const detail::MachineRecoveryData data{recovery_schema,
                                               static_cast<DWORD>(record.state),
                                               boot[0],
                                               boot[1],
                                               boot[2],
                                               boot[3],
                                               record.restart_code,
                                               record.components,
                                               record.boot_sequence};
        check_status(RegSetValueExW(key.get(), recovery_value, 0, REG_BINARY,
                                    reinterpret_cast<const BYTE *>(data.data()), sizeof data),
                     "Cannot save managed installation recovery state");
        flush();
    }

    void clear()
    {
        check_status(RegDeleteValueW(key.get(), recovery_value),
                     "Cannot clear managed installation recovery state");
        flush();
    }

  private:
    std::unique_ptr<std::remove_pointer_t<HKEY>, CloseRegistryKey> key;

    static void check_status(LSTATUS result, std::string_view message)
    {
        if (result != ERROR_SUCCESS)
        {
            win_error(message, static_cast<DWORD>(result));
        }
    }

    void verify_key() const
    {
        constexpr DWORD writes = GENERIC_ALL | GENERIC_WRITE | WRITE_DAC | WRITE_OWNER | DELETE |
                                 KEY_SET_VALUE | KEY_CREATE_SUB_KEY | KEY_CREATE_LINK;
        verify_acl(key.get(), SE_REGISTRY_KEY, writes);
        // Reject a preexisting symbolic-link key, including a broken target.
        DWORD size{};
        const auto link = RegQueryValueExW(key.get(), L"SymbolicLinkValue", nullptr, nullptr, nullptr, &size);
        if (link != ERROR_FILE_NOT_FOUND)
        {
            throw Error(
                Failure::Integrity,
                "Managed installation recovery key is conflicting. Quarantine and inspect the worker");
        }
    }

    void flush() const
    {
        check_status(RegFlushKey(key.get()), "Cannot commit managed installation recovery state");
    }
};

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

std::wstring quote_argument(const std::wstring &value)
{
    std::wstring quoted = L"\"";
    size_t slash_count = 0;
    for (const auto character : value)
    {
        if (character == L'\\')
        {
            ++slash_count;
            continue;
        }

        quoted.append(character == L'"' ? 2 * slash_count + 1 : slash_count, L'\\');
        quoted += character;
        slash_count = 0;
    }

    return quoted.append(2 * slash_count, L'\\') + L"\"";
}

std::wstring windows_folder(int folder)
{
    wchar_t path[MAX_PATH]{};
    const auto status = SHGetFolderPathW(nullptr, folder, nullptr, SHGFP_TYPE_DEFAULT, path);
    if (FAILED(status) || !fs::path(path).is_absolute())
    {
        win_error("Cannot resolve a Windows folder for the managed installer", static_cast<DWORD>(status));
    }

    return path;
}

std::wstring installer_environment(const fs::path &scratch)
{
    wchar_t windows[MAX_PATH]{};
    const auto length = GetSystemWindowsDirectoryW(windows, MAX_PATH);
    if (!length || length >= MAX_PATH)
    {
        win_error("Cannot locate Windows for the managed installer");
    }

    // Setup uses machine and per-user state, including from its 32-bit helpers.
    // Resolve these paths through Windows without forwarding the caller's environment.
    const auto data = windows_folder(CSIDL_COMMON_APPDATA);
    const auto common = windows_folder(CSIDL_PROGRAM_FILES_COMMON);
    const auto programs = windows_folder(CSIDL_PROGRAM_FILES);
    const std::wstring root(windows, length);
    const auto system_drive = fs::path(root).root_name().wstring();
    std::wstring result;
    for (const auto &entry :
         {L"ALLUSERSPROFILE=" + data, L"APPDATA=" + windows_folder(CSIDL_APPDATA),
          L"CommonProgramFiles=" + common,
          L"CommonProgramFiles(x86)=" + windows_folder(CSIDL_PROGRAM_FILES_COMMONX86),
          L"CommonProgramW6432=" + common, L"ComSpec=" + root + L"\\System32\\cmd.exe",
          L"LOCALAPPDATA=" + windows_folder(CSIDL_LOCAL_APPDATA), L"PATH=" + root + L"\\System32;" + root,
          L"ProgramData=" + data, L"ProgramFiles=" + programs,
          L"ProgramFiles(x86)=" + windows_folder(CSIDL_PROGRAM_FILESX86), L"ProgramW6432=" + programs,
          L"SystemDrive=" + system_drive, L"SystemRoot=" + root, L"TEMP=" + scratch.wstring(),
          L"TMP=" + scratch.wstring(), L"USERPROFILE=" + windows_folder(CSIDL_PROFILE), L"WINDIR=" + root})
    {
        result += entry;
        result += L'\0';
    }

    return result;
}

class ProcessAttributes
{
  public:
    ProcessAttributes()
    {
        SIZE_T size{};
        InitializeProcThreadAttributeList(nullptr, attribute_count, 0, &size);
        if (!size)
        {
            win_error("Cannot size managed installer process attributes");
        }

        buffer.resize(size);
        list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer.data());
        if (!InitializeProcThreadAttributeList(list, attribute_count, 0, &size))
        {
            win_error("Cannot initialize managed installer process attributes");
        }
    }

    ~ProcessAttributes()
    {
        DeleteProcThreadAttributeList(list);
    }

    void set(DWORD_PTR attribute, void *value, SIZE_T size) const
    {
        if (!UpdateProcThreadAttribute(list, 0, attribute, value, size, nullptr, nullptr))
        {
            win_error("Cannot set managed installer process attributes");
        }
    }

    LPPROC_THREAD_ATTRIBUTE_LIST list{};

  private:
    static constexpr DWORD attribute_count = 2;
    std::vector<std::byte> buffer;
};

DWORD active_processes(HANDLE job)
{
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION active{};
    if (!QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &active, sizeof active, nullptr))
    {
        win_error("Cannot query the managed installer process tree");
    }

    return active.ActiveProcesses;
}

void capture(HANDLE pipe, std::string &diagnostics, bool &truncated)
{
    // Bound both storage and work per poll, even if a child writes continuously.
    constexpr unsigned reads_per_poll = 4;
    std::array<char, 4096> buffer{};
    for (unsigned read = 0; read < reads_per_poll; ++read)
    {
        DWORD available{};
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr))
        {
            if (GetLastError() == ERROR_BROKEN_PIPE)
            {
                return;
            }

            win_error("Cannot read managed installer diagnostics");
        }

        if (!available)
        {
            return;
        }

        DWORD count{};
        if (!ReadFile(pipe, buffer.data(), (std::min)(available, static_cast<DWORD>(buffer.size())), &count,
                      nullptr))
        {
            win_error("Cannot capture managed installer diagnostics");
        }

        const auto kept = (std::min)(static_cast<size_t>(count), max_diagnostics - diagnostics.size());
        truncated |= kept != count;
        for (size_t index = 0; index < kept; ++index)
        {
            const char character = buffer[index];
            diagnostics += character >= ' ' && character <= '~' ? character : character == '\n' ? '\n' : '.';
        }
    }
}

void stop_tree(HANDLE job)
{
    if (!TerminateJobObject(job, process_failure))
    {
        win_error("Cannot terminate the managed installer process tree");
    }

    const auto deadline = std::chrono::steady_clock::now() + stop_timeout;
    while (active_processes(job))
    {
        if (std::chrono::steady_clock::now() >= deadline)
        {
            throw Error(Failure::Unavailable,
                        "Timed out waiting for the stopped installer tree. Inspect the worker");
        }

        Sleep(poll_ms);
    }
}

environment::Inspection inspect_component(const MachineInstallAction &action, const MachineProbe &probe,
                                          bool exact = false)
{
    auto current = probe(exact ? std::optional{action.install.version} : std::nullopt);
    if (current.required != action.required)
    {
        throw Error(Failure::Conflict, "The machine requirement changed after planning. Rerun doctor");
    }

    return current;
}
} // namespace

bool has_machine_install_authority()
{
    HANDLE raw_token{};
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &raw_token))
    {
        win_error("Cannot query the worker token");
    }

    const Handle token(raw_token);
    TOKEN_ELEVATION elevation{};
    DWORD size{};
    if (!GetTokenInformation(token.get(), TokenElevation, &elevation, sizeof elevation, &size))
    {
        win_error("Cannot query the worker token elevation");
    }

    BYTE administrators[SECURITY_MAX_SID_SIZE]{};
    size = sizeof administrators;
    BOOL member{};
    if (!CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, administrators, &size) ||
        !CheckTokenMembership(nullptr, administrators, &member))
    {
        win_error("Cannot query worker administrator membership");
    }

    return elevation.TokenIsElevated != 0 && member != FALSE;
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

MachineInstallResult detail::run_machine_installer(const MachineInstallRecipe &recipe,
                                                   const fs::path &scratch, const Cancellation &stop,
                                                   const std::function<void()> &before_launch)
{
    check_cancellation(stop);
    const Handle job(CreateJobObjectW(nullptr, nullptr));
    if (!job)
    {
        win_error("Cannot create the managed installer job");
    }

    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof limits))
    {
        win_error("Cannot configure the managed installer job");
    }

    SECURITY_ATTRIBUTES inheritable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE pipe_read{}, pipe_write{};
    if (!CreatePipe(&pipe_read, &pipe_write, &inheritable, 0))
    {
        win_error("Cannot open managed installer diagnostic streams");
    }

    const Handle reader(pipe_read);
    Handle writer(pipe_write);
    if (!SetHandleInformation(reader.get(), HANDLE_FLAG_INHERIT, 0))
    {
        win_error("Cannot protect the diagnostic reader");
    }

    const auto stdin_handle =
        file_handle(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inheritable,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr),
                    "Cannot open noninteractive installer input");
    auto job_handle = job.get();
    std::array handles{stdin_handle.get(), writer.get()};
    ProcessAttributes attributes;
    attributes.set(PROC_THREAD_ATTRIBUTE_JOB_LIST, &job_handle, sizeof job_handle);
    attributes.set(PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles.data(), sizeof handles);

    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof startup;
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = stdin_handle.get();
    startup.StartupInfo.hStdOutput = writer.get();
    startup.StartupInfo.hStdError = writer.get();
    startup.lpAttributeList = attributes.list;
    PROCESS_INFORMATION created{};
    const auto &file = recipe.payload.file;
    auto command = quote_argument(file.wstring());
    for (const auto &arg : recipe.arguments)
    {
        if (arg.find('\0') != std::string::npos)
        {
            throw Error(Failure::Denied, "Managed installer arguments cannot contain NUL");
        }

        command += L' ' + quote_argument(from_utf8(arg).wstring());
    }

    auto environment = installer_environment(scratch);
    check_cancellation(stop);
    constexpr DWORD flags = EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW;
    const auto directory = file.parent_path();
    if (before_launch)
    {
        before_launch();
    }

    if (!CreateProcessW(file.c_str(), command.data(), nullptr, nullptr, TRUE, flags, environment.data(),
                        directory.c_str(), &startup.StartupInfo, &created))
    {
        const auto error = GetLastError();
        return {MachineInstallOutcome::Failed,
                {},
                "Cannot launch the approved executable under the worker identity (Windows error " +
                    std::to_string(error) + ")"};
    }

    const Handle process(created.hProcess);
    CloseHandle(created.hThread);

    writer.reset();
    const auto deadline = std::chrono::steady_clock::now() + machine_timeout;
    MachineInstallResult result{MachineInstallOutcome::Failed};
    bool truncated = false;
    try
    {
        for (;;)
        {
            capture(reader.get(), result.diagnostics, truncated);
            if (!active_processes(job.get()))
            {
                capture(reader.get(), result.diagnostics, truncated);
                DWORD exit{};
                if (!GetExitCodeProcess(process.get(), &exit))
                {
                    win_error("Cannot read the managed installer exit code");
                }

                result.exit_code = exit;
                if (exit == ERROR_SUCCESS)
                {
                    result.outcome = MachineInstallOutcome::Installed;
                }
                else if (!restart_exit(exit))
                {
                    result.reason =
                        "Installer failed. Inspect the worker for partial changes and correct the failure";
                }

                break;
            }

            const bool cancelled = stop && stop();
            if (cancelled || std::chrono::steady_clock::now() >= deadline)
            {
                stop_tree(job.get());
                result.outcome = cancelled ? MachineInstallOutcome::Cancelled : MachineInstallOutcome::Failed;
                result.reason =
                    cancelled ? "Managed installation cancelled. Inspect the worker for partial changes"
                              : "Managed installation timed out. Inspect the worker for partial changes";
                break;
            }

            Sleep(poll_ms);
        }
    }
    catch (const std::exception &error)
    {
        result.outcome = MachineInstallOutcome::Failed;
        result.reason = std::string(error.what()) + ". Inspect the worker for partial changes";
        try
        {
            stop_tree(job.get());
        }
        catch (const std::exception &stopping_error)
        {
            result.outcome = MachineInstallOutcome::Interrupted;
            result.reason += ". ";
            result.reason += stopping_error.what();
        }
    }

    DWORD exit{};
    if (result.outcome != MachineInstallOutcome::Interrupted)
    {
        if (!GetExitCodeProcess(process.get(), &exit))
        {
            result.outcome = MachineInstallOutcome::Interrupted;
            result.reason = "Installer exit status could not be read. Inspect the worker";
        }
        else if (restart_exit(exit))
        {
            result.outcome = MachineInstallOutcome::RestartRequired;
            result.exit_code = exit;
            result.reason = "Restart Windows on this worker, then rerun --managed-setup-only";
        }
    }

    if (truncated)
    {
        result.diagnostics += "\n[installer output truncated]";
    }

    return result;
}

MachineInstallResult detail::execute_machine_install(const MachineInstallAction &action,
                                                     const MachineProbe &probe, const MachineLauncher &launch,
                                                     const Cancellation &stop, bool already_launched)
{
    using enum MachineInstallOutcome;
    MachineInstallResult result{Failed};
    try
    {
        detail::check_cancellation(stop);
        const auto current = inspect_component(action, probe, already_launched);
        if (already_launched && (current.state != environment::InspectionState::satisfied ||
                                 current.detected.version != action.install.version))
        {
            throw Error(Failure::Integrity, "The shared installer did not supply this approved component "
                                            "version. " +
                                                current.detected.detail);
        }

        if (current.state == environment::InspectionState::satisfied)
        {
            return {Reused, {}, {}, {}, current.detected};
        }

        if (current.state != environment::InspectionState::missing)
        {
            throw Error(Failure::Conflict,
                        "The machine prerequisite is no longer missing. Correct its state and rerun doctor");
        }

        result = launch();
        if (result.outcome == Installed)
        {
            const auto verified = inspect_component(action, probe, true);
            if (verified.state != environment::InspectionState::satisfied ||
                verified.detected.version != action.install.version)
            {
                throw Error(Failure::Integrity, "Installer reported success but inspection could not verify "
                                                "the approved component version. " +
                                                    verified.detected.detail);
            }

            result.verified = verified.detected;
            result.recovery.reset();
        }

        return result;
    }
    catch (const Error &error)
    {
        result.outcome = error.failure == Failure::Cancelled ? Cancelled : Failed;
        result.reason = error.what();
    }
    catch (const std::exception &error)
    {
        result.outcome = Failed;
        result.reason = error.what();
    }

    return result;
}

void detail::verify_machine_install_inputs(const MachineInstallAction &action,
                                           const MachinePolicyReader &policy, const Cancellation &stop)
{
    const auto &file = action.install.payload.file;
    const auto measured = artifacts::measure(file, [&] { check_cancellation(stop); });
    if (measured.sha256 != action.install.payload.sha256 || file.extension() != L".exe" ||
        !windows_executable(file))
    {
        throw Error(Failure::Integrity, "The approved installer payload changed or is not a compatible .exe");
    }

    const auto &layout_pin = action.install.layout_sha256;
    if (!layout_pin.empty() && machine_layout_identity(file.parent_path(), stop) != layout_pin)
    {
        throw Error(Failure::Integrity, "The approved installer layout SHA-256 changed. Rerun plan");
    }

    const auto approved = select_machine_install(action.install.scope.component, action.required, policy());
    if (const auto *unavailable = std::get_if<Unavailable>(&approved))
    {
        throw Error(unavailable->failure, unavailable->reason);
    }

    if (std::get<MachineInstallAction>(approved) != action)
    {
        throw Error(Failure::Integrity,
                    "The approved recipe, executable identity or arguments changed. Rerun plan");
    }
}

void detail::with_machine_install_lock(const wchar_t *name, bool protected_lock, const Cancellation &stop,
                                       const std::function<void()> &work)
{
    const MachineLock lock(name, protected_lock, stop);
    check_cancellation(stop);
    work();
}

detail::MachineBoot detail::current_machine_boot()
{
    return windows_boot();
}

detail::MachineRecovery detail::decode_machine_recovery(std::span<const unsigned long> data)
{
    using enum MachineRecoveryState;
    const bool legacy = data.size() == legacy_recovery_words && data.front() == legacy_recovery_schema;
    const bool current =
        data.size() == MachineRecoveryData{}.size() && data.front() == recovery_schema && data.back() != 0;
    if (!legacy && !current)
    {
        throw Error(Failure::Integrity,
                    "Managed installation recovery state is invalid. Quarantine and inspect the worker");
    }

    const auto state = static_cast<MachineRecoveryState>(data[1]);
    const MachineBootId boot{static_cast<unsigned>(data[2]), static_cast<unsigned>(data[3]),
                             static_cast<unsigned>(data[4]), static_cast<unsigned>(data[5])};
    const auto components = static_cast<unsigned>(data[7]);
    if ((state != Installing && state != Partial && state != CancelledInstall && state != Restart) ||
        boot == MachineBootId{} || (state == Restart ? !restart_exit(data[6]) : data[6] != 0) ||
        !components || (components & ~supported_components) != 0)
    {
        throw Error(Failure::Integrity,
                    "Managed installation recovery state is invalid. Quarantine and inspect the worker");
    }

    return {state, boot, data[6], components, legacy ? 0 : data.back()};
}

std::optional<MachineInstallResult> detail::machine_recovery_gate(const MachineRecovery &record,
                                                                  const MachineBoot &current,
                                                                  bool machine_phase)
{
    using enum MachineInstallOutcome;
    using enum MachineRecoveryState;
    const bool interrupted = record.state == Installing;
    const bool restart = record.state == Restart;
    const bool crossed_boot =
        current.full &&
        (record.boot_sequence != 0 ? current.sequence > record.boot_sequence : current.id != record.boot);
    const auto code = restart ? std::optional{record.restart_code} : std::nullopt;
    if (restart && !crossed_boot)
    {
        return MachineInstallResult{
            RestartRequired, code, "Restart Windows on this worker, then rerun --managed-setup-only", {}, {},
            record.state};
    }

    if (interrupted && !crossed_boot)
    {
        return MachineInstallResult{
            machine_phase ? RestartRequired : Failed,
            {},
            machine_phase
                ? "The previous installer was interrupted. Restart Windows, then rerun --managed-setup-only"
                : "Installation is active or was interrupted. Wait for the managed phase or have an "
                  "administrator rerun --managed-setup-only to determine if a restart is needed",
            {},
            {},
            record.state};
    }

    if (!machine_phase)
    {
        return MachineInstallResult{
            Failed, code, "Run --managed-setup-only on this worker to re-probe and finish recovery",
            {},     {},   record.state};
    }

    return {};
}

std::optional<MachineInstallResult> machine_recovery_blocker()
{
    const auto record = MachineJournal(false).read();
    if (!record)
    {
        return {};
    }

    const auto boot = detail::current_machine_boot();
    return detail::machine_recovery_gate(*record, boot, false);
}

std::optional<MachineInstallResult> run_machine_install_phase(std::span<const MachineComponent> components,
                                                              const MachineInstallWork &work,
                                                              const Cancellation &stop)
{
    using enum MachineInstallOutcome;
    using enum MachineRecoveryState;
    try
    {
        const auto verify_authority = [] {
            if (!has_machine_install_authority())
            {
                throw Error(Failure::Denied,
                            "Managed machine installation requires an already elevated administrator worker");
            }
        };
        verify_authority();
        std::optional<MachineInstallResult> blocked;
        detail::with_machine_install_lock(install_mutex_name, true, stop, [&] {
            verify_authority();
            unsigned scope = 0;
            for (const auto component : components)
            {
                scope |= component_bit(component);
            }

            MachineJournal journal(true);
            const auto previous = journal.read();
            if (previous)
            {
                const auto boot = detail::current_machine_boot();
                blocked = detail::machine_recovery_gate(*previous, boot, true);
                if (blocked)
                {
                    return;
                }

                if ((previous->components & scope) != previous->components)
                {
                    blocked = MachineInstallResult{
                        Failed,
                        {},
                        "Rerun --managed-setup-only with a source workflow that verifies all prerequisites "
                        "from the interrupted or incomplete phase",
                        {},
                        {},
                        previous->state};
                    return;
                }
            }

            bool has_record = previous.has_value();
            const auto install = [&](const MachineInstallAction &action, const MachinePolicyReader &policy,
                                     const MachineProbe &probe,
                                     bool already_launched) -> MachineInstallResult {
                try
                {
                    detail::check_cancellation(stop);
                    if ((scope & component_bit(action.install.scope.component)) == 0)
                    {
                        throw Error(Failure::Conflict,
                                    "The machine component is outside the verification scope");
                    }

                    const auto &file = action.install.payload.file;
                    LockedInputs inputs;
                    inputs.lock_layout(file, stop);
                    detail::verify_machine_install_inputs(action, policy, stop);
                    return detail::execute_machine_install(
                        action, probe,
                        [&] {
                            const InstallerScratch scratch(file.parent_path().parent_path());
                            const auto boot = detail::current_machine_boot();
                            auto result =
                                detail::run_machine_installer(action.install, scratch.path, stop, [&] {
                                    journal.save({Installing, boot.id, 0, scope, boot.sequence});
                                    has_record = true;
                                });
                            if (result.outcome == Interrupted)
                            {
                                result.recovery = Installing;
                                return result;
                            }

                            if (result.outcome == RestartRequired)
                            {
                                journal.save(
                                    {Restart, boot.id, result.exit_code.value(), scope, boot.sequence});
                                result.recovery = Restart;
                            }
                            else
                            {
                                const auto state = result.outcome == Cancelled ? CancelledInstall : Partial;
                                journal.save({state, boot.id, 0, scope, boot.sequence});
                                result.recovery = state;
                            }

                            return result;
                        },
                        stop, already_launched);
                }
                catch (const Error &error)
                {
                    return {error.failure == Failure::Cancelled ? Cancelled : Failed, {}, error.what()};
                }
            };
            if (work(install))
            {
                detail::check_cancellation(stop);
                if (has_record)
                {
                    journal.clear();
                }
            }
        });
        return blocked;
    }
    catch (const Error &error)
    {
        return MachineInstallResult{
            error.failure == Failure::Cancelled ? Cancelled : Failed, {}, error.what()};
    }
    catch (const std::exception &error)
    {
        return MachineInstallResult{Failed, {}, error.what()};
    }
}
} // namespace dh::provisioning
#endif
