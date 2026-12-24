#include "setup_internals.hpp"
#include <platform_contracts/effects.hpp>
#define NOMINMAX
#include <aclapi.h>
#include <array>
#include <bcrypt.h>
#include <chrono>
#include <memory>
#include <windows.h>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "bcrypt.lib")

namespace dh::provisioning::detail
{
namespace fs = std::filesystem;

namespace
{
constexpr auto installer_timeout = std::chrono::minutes(10);
constexpr DWORD poll_milliseconds = 50;
constexpr DWORD failed_installer = 1;

struct Close
{
    void operator()(HANDLE handle) const
    {
        CloseHandle(handle);
    }
};

using Handle = std::unique_ptr<void, Close>;

struct Free
{
    void operator()(void *value) const
    {
        LocalFree(value);
    }
};

using LocalAllocation = std::unique_ptr<void, Free>;

dh::Error installer_error(std::string_view operation, DWORD code = GetLastError())
{
    return {ErrorCode::Unavailable, std::string(operation) + " (Windows error " + std::to_string(code) + ")"};
}

dh::Error reap_installer(dh::Error error, HANDLE process, HANDLE job)
{
    const auto terminated =
        job ? TerminateJobObject(job, failed_installer) : TerminateProcess(process, failed_installer);
    if (!terminated || WaitForSingleObject(process, 10'000) != WAIT_OBJECT_0)
    {
        error.message += "; cannot stop unattended installer cleanly";
    }

    return error;
}

Result<Handle> limited_token(const fs::path &io)
{
    HANDLE original{};
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE | TOKEN_ASSIGN_PRIMARY,
                          &original))
    {
        return Result<Handle>::failure(installer_error("Cannot open the worker token"));
    }

    const Handle worker(original);
    TOKEN_ELEVATION elevation{};
    DWORD bytes{};
    if (!GetTokenInformation(worker.get(), TokenElevation, &elevation, sizeof elevation, &bytes))
    {
        return Result<Handle>::failure(installer_error("Cannot verify worker token elevation"));
    }

    if (elevation.TokenIsElevated)
    {
        return Result<Handle>::failure(
            {error_code(Failure::Denied), "Run unattended installer preparation from a non-elevated worker"});
    }

    // A distinct restricting SID grants write access only where the provider adds its ACE.
    std::array<DWORD, 4> random{};
    if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(random.data()), sizeof random,
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
    {
        return Result<Handle>::failure(
            {error_code(Failure::Unavailable), "Cannot generate a provisioning security identifier"});
    }

    SID_IDENTIFIER_AUTHORITY authority = SECURITY_NT_AUTHORITY;
    PSID restriction{};
    if (!AllocateAndInitializeSid(&authority, 5, SECURITY_NT_NON_UNIQUE, random[0], random[1], random[2],
                                  random[3], 0, 0, 0, &restriction))
    {
        return Result<Handle>::failure(installer_error("Cannot allocate a provisioning security identifier"));
    }

    const std::unique_ptr<void, decltype(&FreeSid)> sid(restriction, FreeSid);
    PACL previous{};
    PSECURITY_DESCRIPTOR descriptor{};
    const auto read = GetNamedSecurityInfoW(io.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr,
                                            nullptr, &previous, nullptr, &descriptor);
    const LocalAllocation original_acl(descriptor);
    if (read != ERROR_SUCCESS || !previous)
    {
        return Result<Handle>::failure(
            installer_error("Cannot read a restricted installer workspace ACL", read));
    }

    EXPLICIT_ACCESSW access{};
    access.grfAccessPermissions =
        FILE_GENERIC_READ | FILE_GENERIC_WRITE | FILE_GENERIC_EXECUTE | DELETE | FILE_DELETE_CHILD;
    access.grfAccessMode = GRANT_ACCESS;
    access.grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
    BuildTrusteeWithSidW(&access.Trustee, sid.get());
    PACL updated{};
    const auto build = SetEntriesInAclW(1, &access, previous, &updated);
    const LocalAllocation granting_acl(updated);
    if (build != ERROR_SUCCESS)
    {
        return Result<Handle>::failure(
            installer_error("Cannot build a restricted installer workspace ACL", build));
    }

    auto writable_path = io.native();
    const auto grant = SetNamedSecurityInfoW(writable_path.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
                                             nullptr, nullptr, updated, nullptr);
    if (grant != ERROR_SUCCESS)
    {
        return Result<Handle>::failure(
            installer_error("Cannot grant write access to the private installer workspace", grant));
    }

    SID_AND_ATTRIBUTES restricting{sid.get(), 0};
    HANDLE token{};
    if (!CreateRestrictedToken(worker.get(), DISABLE_MAX_PRIVILEGE | WRITE_RESTRICTED, 0, nullptr, 0, nullptr,
                               1, &restricting, &token))
    {
        return Result<Handle>::failure(installer_error("Cannot create a write-restricted installer token"));
    }

    return Result<Handle>::success(Handle(token));
}

Result<std::wstring> environment_for(const fs::path &scratch)
{
    wchar_t windows[MAX_PATH]{};
    const auto count = GetSystemWindowsDirectoryW(windows, MAX_PATH);
    if (!count || count >= MAX_PATH)
    {
        return Result<std::wstring>::failure(installer_error("Cannot locate the Windows system directory"));
    }

    std::wstring environment = L"SystemRoot=";
    environment.append(windows, count);
    environment += L'\0';
    environment += L"TEMP=" + scratch.native();
    environment += L'\0';
    environment += L"TMP=" + scratch.native();
    environment += L'\0';
    return Result<std::wstring>::success(std::move(environment));
}

Result<Handle> installer_job()
{
    Handle job(CreateJobObjectW(nullptr, nullptr));
    if (!job)
    {
        return Result<Handle>::failure(installer_error("Cannot create installer job"));
    }

    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags =
        JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_ACTIVE_PROCESS;
    limits.BasicLimitInformation.ActiveProcessLimit = 1;
    if (!SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof limits))
    {
        return Result<Handle>::failure(installer_error("Cannot configure installer job limits"));
    }

    JOBOBJECT_BASIC_UI_RESTRICTIONS ui{};
    ui.UIRestrictionsClass = JOB_OBJECT_UILIMIT_HANDLES | JOB_OBJECT_UILIMIT_EXITWINDOWS |
                             JOB_OBJECT_UILIMIT_SYSTEMPARAMETERS | JOB_OBJECT_UILIMIT_DESKTOP;
    if (!SetInformationJobObject(job.get(), JobObjectBasicUIRestrictions, &ui, sizeof ui))
    {
        return Result<Handle>::failure(installer_error("Cannot configure installer job UI restrictions"));
    }

    return Result<Handle>::success(std::move(job));
}

Result<void> wait_for_installer(HANDLE process, HANDLE job, const Cancellation &stop)
{
    const auto deadline = platform::MonotonicClock::now() + installer_timeout;
    for (;;)
    {
        const auto wait = WaitForSingleObject(process, poll_milliseconds);
        if (wait == WAIT_OBJECT_0)
        {
            return Result<void>::success();
        }

        if (wait != WAIT_TIMEOUT)
        {
            return Result<void>::failure(
                reap_installer(installer_error("Cannot wait for unattended installer"), process, job));
        }

        const bool cancelled = stop && stop();
        if (cancelled || platform::MonotonicClock::now() >= deadline)
        {
            if (!TerminateJobObject(job, failed_installer) ||
                WaitForSingleObject(process, 10'000) != WAIT_OBJECT_0)
            {
                return Result<void>::failure(installer_error("Cannot stop unattended installer cleanly"));
            }

            if (cancelled)
            {
                return Result<void>::failure({error_code(Failure::Cancelled), cancellation_reason});
            }

            return Result<void>::failure(
                {error_code(Failure::Unavailable), "Unattended installer exceeded the ten-minute limit"});
        }
    }
}
} // namespace

Result<void> run_installer(const fs::path &file, const fs::path &io, const fs::path &installation,
                           const Cancellation &stop)
{
    auto active_result = check_cancellation(stop);
    if (auto *error = active_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto token_result = limited_token(io);
    if (auto *error = token_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &token = *token_result.value_if();

    const auto scratch = io / "scratch";
    std::error_code status;
    if (!fs::create_directory(scratch, status))
    {
        return Result<void>::failure(
            staging_error("Cannot reserve unattended installer scratch", scratch, status));
    }

    auto environment_result = environment_for(scratch);
    if (auto *error = environment_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto job_result = installer_job();
    if (auto *error = job_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &job = *job_result.value_if();

    auto &environment = *environment_result.value_if();

    // An explicit executable and a fixed argument shape keep game data out of the command line.
    auto command = L"\"" + file.native() + L"\" --destination \"" + installation.native() + L"\"";
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION created{};
    if (!CreateProcessAsUserW(token.get(), file.c_str(), command.data(), nullptr, nullptr, FALSE,
                              CREATE_SUSPENDED | DETACHED_PROCESS | CREATE_UNICODE_ENVIRONMENT,
                              environment.data(), file.parent_path().c_str(), &startup, &created))
    {
        return Result<void>::failure(
            installer_error("Cannot start the pinned installer with the restricted worker token"));
    }

    const Handle process(created.hProcess);
    const Handle thread(created.hThread);
    if (!AssignProcessToJobObject(job.get(), process.get()))
    {
        auto error = installer_error("Cannot assign the suspended installer to its job");
        return Result<void>::failure(reap_installer(std::move(error), process.get(), nullptr));
    }

    if (ResumeThread(thread.get()) == static_cast<DWORD>(-1))
    {
        return Result<void>::failure(reap_installer(installer_error("Cannot resume the restricted installer"),
                                                    process.get(), job.get()));
    }

    auto completed_result = wait_for_installer(process.get(), job.get(), stop);
    if (auto *error = completed_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    DWORD code{};
    if (!GetExitCodeProcess(process.get(), &code))
    {
        return Result<void>::failure(installer_error("Cannot read the unattended installer exit code"));
    }

    if (code != ERROR_SUCCESS)
    {
        return Result<void>::failure({error_code(Failure::Unavailable),
                                      "Unattended installer failed with exit code " + std::to_string(code)});
    }

    return check_cancellation(stop);
}
} // namespace dh::provisioning::detail
