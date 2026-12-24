#include "machine_security_windows.hpp"
#include <algorithm>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/process.hpp>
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

Result<std::wstring> windows_folder(int folder)
{
    wchar_t path[MAX_PATH]{};
    const auto status = SHGetFolderPathW(nullptr, folder, nullptr, SHGFP_TYPE_DEFAULT, path);
    if (FAILED(status) || !fs::path(path).is_absolute())
    {
        return Result<std::wstring>::failure(win_error(
            "Cannot resolve a Windows folder for the managed installer", static_cast<DWORD>(status)));
    }

    return Result<std::wstring>::success(path);
}

Result<std::wstring> installer_environment(const fs::path &scratch)
{
    wchar_t windows[MAX_PATH]{};
    const auto length = GetSystemWindowsDirectoryW(windows, MAX_PATH);
    if (!length || length >= MAX_PATH)
    {
        return Result<std::wstring>::failure(win_error("Cannot locate Windows for the managed installer"));
    }

    // Resolve machine and per-user state without forwarding the caller's environment.
    constexpr std::pair<const wchar_t *, int> folders[]{
        {L"ALLUSERSPROFILE=", CSIDL_COMMON_APPDATA},
        {L"APPDATA=", CSIDL_APPDATA},
        {L"CommonProgramFiles=", CSIDL_PROGRAM_FILES_COMMON},
        {L"CommonProgramFiles(x86)=", CSIDL_PROGRAM_FILES_COMMONX86},
        {L"CommonProgramW6432=", CSIDL_PROGRAM_FILES_COMMON},
        {L"LOCALAPPDATA=", CSIDL_LOCAL_APPDATA},
        {L"ProgramData=", CSIDL_COMMON_APPDATA},
        {L"ProgramFiles=", CSIDL_PROGRAM_FILES},
        {L"ProgramFiles(x86)=", CSIDL_PROGRAM_FILESX86},
        {L"ProgramW6432=", CSIDL_PROGRAM_FILES},
        {L"USERPROFILE=", CSIDL_PROFILE},
    };
    std::vector<std::wstring> entries;
    for (const auto &[name, folder] : folders)
    {
        auto path_result = windows_folder(folder);
        if (auto *error = path_result.error_if())
        {
            return Result<std::wstring>::failure(std::move(*error));
        }

        const auto &path = *path_result.value_if();

        entries.push_back(name + path);
    }

    const std::wstring root(windows, length);
    const auto system_drive = fs::path(root).root_name().native();
    for (auto entry : {L"ComSpec=" + root + L"\\System32\\cmd.exe", L"PATH=" + root + L"\\System32;" + root,
                       L"SystemDrive=" + system_drive, L"SystemRoot=" + root, L"TEMP=" + scratch.native(),
                       L"TMP=" + scratch.native(), L"WINDIR=" + root})
    {
        entries.push_back(std::move(entry));
    }

    std::ranges::sort(entries, [](const auto &left, const auto &right) {
        return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    });
    std::wstring result;
    for (const auto &entry : entries)
    {
        result += entry;
        result += L'\0';
    }

    return Result<std::wstring>::success(std::move(result));
}

class ProcessAttributes
{
  public:
    Result<void> initialize()
    {
        SIZE_T size{};
        InitializeProcThreadAttributeList(nullptr, attribute_count, 0, &size);
        if (!size)
        {
            return Result<void>::failure(win_error("Cannot size managed installer process attributes"));
        }

        buffer.resize(size);
        auto candidate = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer.data());
        if (!InitializeProcThreadAttributeList(candidate, attribute_count, 0, &size))
        {
            return Result<void>::failure(win_error("Cannot initialize managed installer process attributes"));
        }

        list = candidate;
        return Result<void>::success();
    }

    ~ProcessAttributes()
    {
        if (list)
        {
            DeleteProcThreadAttributeList(list);
        }
    }

    Result<void> set(DWORD_PTR attribute, void *value, SIZE_T size) const
    {
        if (!UpdateProcThreadAttribute(list, 0, attribute, value, size, nullptr, nullptr))
        {
            return Result<void>::failure(win_error("Cannot set managed installer process attributes"));
        }

        return Result<void>::success();
    }

    LPPROC_THREAD_ATTRIBUTE_LIST list{};

  private:
    static constexpr DWORD attribute_count = 2;
    std::vector<std::byte> buffer;
};

Result<DWORD> active_processes(HANDLE job)
{
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION active{};
    if (!QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &active, sizeof active, nullptr))
    {
        return Result<DWORD>::failure(win_error("Cannot query the managed installer process tree"));
    }

    return Result<DWORD>::success(active.ActiveProcesses);
}

Result<void> capture(HANDLE pipe, std::string &diagnostics, bool &truncated)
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
                return Result<void>::success();
            }

            return Result<void>::failure(win_error("Cannot read managed installer diagnostics"));
        }

        if (!available)
        {
            return Result<void>::success();
        }

        DWORD count{};
        if (!ReadFile(pipe, buffer.data(), (std::min)(available, static_cast<DWORD>(buffer.size())), &count,
                      nullptr))
        {
            return Result<void>::failure(win_error("Cannot capture managed installer diagnostics"));
        }

        const auto kept = (std::min)(static_cast<size_t>(count), max_diagnostics - diagnostics.size());
        truncated |= kept != count;
        for (size_t index = 0; index < kept; ++index)
        {
            const char character = buffer[index];
            diagnostics += character >= ' ' && character <= '~' ? character : character == '\n' ? '\n' : '.';
        }
    }

    return Result<void>::success();
}

Result<void> stop_tree(HANDLE job)
{
    if (!TerminateJobObject(job, process_failure))
    {
        return Result<void>::failure(win_error("Cannot terminate the managed installer process tree"));
    }

    const auto deadline = platform::MonotonicClock::now() + stop_timeout;
    for (;;)
    {
        auto active_result = active_processes(job);
        if (auto *error = active_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &active = *active_result.value_if();

        if (!active)
        {
            return Result<void>::success();
        }

        if (platform::MonotonicClock::now() >= deadline)
        {
            return Result<void>::failure(
                {ErrorCode::Unavailable,
                 "Timed out waiting for the stopped installer tree. Inspect the worker"});
        }

        Sleep(poll_ms);
    }
}

Result<void> read_install_completion(HANDLE process, MachineInstallResult &result)
{
    DWORD exit{};
    if (!GetExitCodeProcess(process, &exit))
    {
        return Result<void>::failure(win_error("Cannot read the managed installer exit code"));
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

    return Result<void>::success();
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

Result<void> monitor_installer(HANDLE process, HANDLE job, HANDLE reader, const Cancellation &stop,
                               MachineInstallResult &result, bool &truncated)
{
    const auto deadline = platform::MonotonicClock::now() + machine_timeout;
    for (;;)
    {
        auto captured_result = capture(reader, result.diagnostics, truncated);
        if (auto *error = captured_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto active_result = active_processes(job);
        if (auto *error = active_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &active = *active_result.value_if();

        if (!active)
        {
            auto remaining_result = capture(reader, result.diagnostics, truncated);
            if (auto *error = remaining_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            return read_install_completion(process, result);
        }

        auto status = detail::check_cancellation(stop);
        const auto *error = status.error_if();
        if (error && error->code != ErrorCode::Cancelled)
        {
            return status;
        }

        if (error || platform::MonotonicClock::now() >= deadline)
        {
            result.outcome = error ? MachineInstallOutcome::Cancelled : MachineInstallOutcome::Failed;
            result.reason = error ? "Managed installation cancelled. Inspect the worker for partial changes"
                                  : "Managed installation timed out. Inspect the worker for partial changes";
            if (auto stopped = stop_tree(job); !stopped)
            {
                result.outcome = MachineInstallOutcome::Interrupted;
                result.reason += ". " + stopped.error_if()->message;
            }

            return Result<void>::success();
        }

        Sleep(poll_ms);
    }
}

MachineInstallResult collect_managed_install(HANDLE process, HANDLE job, HANDLE reader,
                                             const Cancellation &stop)
{
    MachineInstallResult result{MachineInstallOutcome::Failed};
    bool truncated = false;
    if (auto monitored = monitor_installer(process, job, reader, stop, result, truncated); !monitored)
    {
        result.reason = monitored.error_if()->message + ". Inspect the worker for partial changes";
        if (auto stopped = stop_tree(job); !stopped)
        {
            result.outcome = MachineInstallOutcome::Interrupted;
            result.reason += ". " + stopped.error_if()->message;
        }
    }

    finish_install_exit(process, result);
    if (truncated)
    {
        result.diagnostics += "\n[installer output truncated]";
    }

    return result;
}

Result<std::wstring> managed_command(const MachineInstallRecipe &recipe)
{
    auto command = platform::quote_windows_argument(recipe.payload.file.native());
    for (const auto &arg : recipe.arguments)
    {
        if (arg.find('\0') != std::string::npos)
        {
            return Result<std::wstring>::failure(
                {ErrorCode::InvalidInput, "Managed installer arguments cannot contain NUL"});
        }

        auto path_result = platform::path_from_utf8(arg);
        if (auto *error = path_result.error_if())
        {
            return Result<std::wstring>::failure(std::move(*error));
        }

        const auto &path = *path_result.value_if();

        command += L' ' + platform::quote_windows_argument(path.native());
    }

    return Result<std::wstring>::success(std::move(command));
}

Result<MachineInstallResult> launch_managed(const MachineInstallRecipe &recipe, const fs::path &scratch,
                                            const Cancellation &stop,
                                            const std::function<Result<void>()> &before_launch,
                                            const ProcessAttributes &attributes, HANDLE stdin_handle,
                                            HANDLE job, HANDLE reader, Handle &writer)
{
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof startup;
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = stdin_handle;
    startup.StartupInfo.hStdOutput = writer.get();
    startup.StartupInfo.hStdError = writer.get();
    startup.lpAttributeList = attributes.list;
    PROCESS_INFORMATION created{};
    const auto &file = recipe.payload.file;
    auto command_result = managed_command(recipe);
    if (auto *error = command_result.error_if())
    {
        return Result<MachineInstallResult>::failure(std::move(*error));
    }

    auto environment_result = installer_environment(scratch);
    if (auto *error = environment_result.error_if())
    {
        return Result<MachineInstallResult>::failure(std::move(*error));
    }

    auto still_active_result = detail::check_cancellation(stop);
    if (auto *error = still_active_result.error_if())
    {
        return Result<MachineInstallResult>::failure(std::move(*error));
    }

    auto &command = *command_result.value_if();
    auto &environment = *environment_result.value_if();
    constexpr DWORD flags = EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW;
    const auto directory = file.parent_path();
    if (before_launch)
    {
        auto journal_result = before_launch();
        if (auto *error = journal_result.error_if())
        {
            return Result<MachineInstallResult>::failure(std::move(*error));
        }
    }

    if (!CreateProcessW(file.c_str(), command.data(), nullptr, nullptr, TRUE, flags, environment.data(),
                        directory.c_str(), &startup.StartupInfo, &created))
    {
        const auto error = GetLastError();
        return Result<MachineInstallResult>::success(MachineInstallResult{
            MachineInstallOutcome::Failed,
            {},
            "Cannot launch the approved executable under the worker identity (Windows error " +
                std::to_string(error) + ")"});
    }

    const Handle process(created.hProcess);
    const Handle thread(created.hThread);

    writer.reset();
    return Result<MachineInstallResult>::success(collect_managed_install(process.get(), job, reader, stop));
}

} // namespace

Result<MachineInstallResult> detail::run_machine_installer(const MachineInstallRecipe &recipe,
                                                           const fs::path &scratch, const Cancellation &stop,
                                                           const std::function<Result<void>()> &before_launch)
{
    auto active_result = check_cancellation(stop);
    if (auto *error = active_result.error_if())
    {
        return Result<MachineInstallResult>::failure(std::move(*error));
    }

    const Handle job(CreateJobObjectW(nullptr, nullptr));
    if (!job)
    {
        return Result<MachineInstallResult>::failure(win_error("Cannot create the managed installer job"));
    }

    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof limits))
    {
        return Result<MachineInstallResult>::failure(win_error("Cannot configure the managed installer job"));
    }

    SECURITY_ATTRIBUTES inheritable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE pipe_read{}, pipe_write{};
    if (!CreatePipe(&pipe_read, &pipe_write, &inheritable, 0))
    {
        return Result<MachineInstallResult>::failure(
            win_error("Cannot open managed installer diagnostic streams"));
    }

    const Handle reader(pipe_read);
    Handle writer(pipe_write);
    if (!SetHandleInformation(reader.get(), HANDLE_FLAG_INHERIT, 0))
    {
        return Result<MachineInstallResult>::failure(win_error("Cannot protect the diagnostic reader"));
    }

    auto stdin_handle_result =
        file_handle(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inheritable,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr),
                    "Cannot open noninteractive installer input");
    if (auto *error = stdin_handle_result.error_if())
    {
        return Result<MachineInstallResult>::failure(std::move(*error));
    }

    const auto &stdin_handle = *stdin_handle_result.value_if();

    auto job_handle = job.get();
    std::array handles{stdin_handle.get(), writer.get()};
    ProcessAttributes attributes;
    auto initialized_result = attributes.initialize();
    if (auto *error = initialized_result.error_if())
    {
        return Result<MachineInstallResult>::failure(std::move(*error));
    }

    auto job_list_result = attributes.set(PROC_THREAD_ATTRIBUTE_JOB_LIST, &job_handle, sizeof job_handle);
    if (auto *error = job_list_result.error_if())
    {
        return Result<MachineInstallResult>::failure(std::move(*error));
    }

    auto handles_list_result =
        attributes.set(PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles.data(), sizeof handles);
    if (auto *error = handles_list_result.error_if())
    {
        return Result<MachineInstallResult>::failure(std::move(*error));
    }

    return launch_managed(recipe, scratch, stop, before_launch, attributes, stdin_handle.get(), job.get(),
                          reader.get(), writer);
}
} // namespace dh::provisioning
