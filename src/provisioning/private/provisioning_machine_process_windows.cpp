#include "provisioning_machine_security_windows.hpp"
#include <darkhephy/platform_contracts/effects.hpp>
#include <darkhephy/platform_contracts/legacy/paths.hpp>
#include <darkhephy/platform_contracts/process.hpp>
#include <shlobj.h>

#pragma comment(lib, "shell32.lib")

namespace dh::provisioning
{
namespace fs = std::filesystem;

namespace
{
using namespace detail::windows;
constexpr auto machine_timeout = std::chrono::minutes(45);
constexpr auto stop_timeout = std::chrono::seconds(10);
constexpr unsigned poll_ms = 50;
constexpr unsigned process_failure = 1;
constexpr size_t max_diagnostics = 8192;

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

    const auto deadline = platform::MonotonicClock::now() + stop_timeout;
    while (active_processes(job))
    {
        if (platform::MonotonicClock::now() >= deadline)
        {
            throw Error(Failure::Unavailable,
                        "Timed out waiting for the stopped installer tree. Inspect the worker");
        }

        Sleep(poll_ms);
    }
}

void read_install_completion(HANDLE process, MachineInstallResult &result)
{
    DWORD exit{};
    if (!GetExitCodeProcess(process, &exit))
    {
        win_error("Cannot read the managed installer exit code");
    }

    result.exit_code = exit;
    if (exit == ERROR_SUCCESS)
    {
        result.outcome = MachineInstallOutcome::Installed;
    }
    else if (!detail::installer_restart_exit(exit))
    {
        result.reason = "Installer failed. Inspect the worker for partial changes and correct the failure";
    }
}

void finish_install_exit(HANDLE process, MachineInstallResult &result)
{
    using enum MachineInstallOutcome;
    DWORD exit{};
    if (result.outcome != Interrupted)
    {
        if (!GetExitCodeProcess(process, &exit))
        {
            result.outcome = Interrupted;
            result.reason = "Installer exit status could not be read. Inspect the worker";
        }
        else if (detail::installer_restart_exit(exit))
        {
            result.outcome = RestartRequired;
            result.exit_code = exit;
            result.reason = "Restart Windows on this worker, then rerun --managed-setup-only";
        }
    }
}

MachineInstallResult collect_managed_install(HANDLE process, HANDLE job, HANDLE reader,
                                             const Cancellation &stop)
{
    const auto deadline = platform::MonotonicClock::now() + machine_timeout;
    MachineInstallResult result{MachineInstallOutcome::Failed};
    bool truncated = false;
    try
    {
        for (;;)
        {
            capture(reader, result.diagnostics, truncated);
            if (!active_processes(job))
            {
                capture(reader, result.diagnostics, truncated);
                read_install_completion(process, result);
                break;
            }

            const bool cancelled = stop && stop();
            if (cancelled || platform::MonotonicClock::now() >= deadline)
            {
                stop_tree(job);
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
            stop_tree(job);
        }
        catch (const std::exception &stopping_error)
        {
            result.outcome = MachineInstallOutcome::Interrupted;
            result.reason += ". ";
            result.reason += stopping_error.what();
        }
    }

    finish_install_exit(process, result);

    if (truncated)
    {
        result.diagnostics += "\n[installer output truncated]";
    }

    return result;
}

} // namespace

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
    auto command = platform::quote_windows_argument(file.wstring());
    for (const auto &arg : recipe.arguments)
    {
        if (arg.find('\0') != std::string::npos)
        {
            throw Error(Failure::Denied, "Managed installer arguments cannot contain NUL");
        }

        command += L' ' + platform::quote_windows_argument(from_utf8(arg).wstring());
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
    return collect_managed_install(process.get(), job.get(), reader.get(), stop);
}
} // namespace dh::provisioning
