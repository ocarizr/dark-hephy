#define NOMINMAX
#include "provisioning_fixture_process.hpp"
#include "provisioning_managed_support.hpp"
#include <windows.h>

namespace tests
{
fs::path fixture_binary(const fs::path &filename)
{
    static int module_anchor;
    HMODULE module{};
    Assert::IsTrue(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                          GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                      reinterpret_cast<LPCWSTR>(&module_anchor), &module) != 0);
    wchar_t path[MAX_PATH]{};
    const auto size = GetModuleFileNameW(module, path, MAX_PATH);
    Assert::IsTrue(size > 0 && size < MAX_PATH);
    return fs::path(path).parent_path() / filename;
}

void require_standard_installer_worker()
{
    HANDLE token{};
    Assert::IsTrue(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token) != 0);
    TOKEN_ELEVATION elevation{};
    DWORD size{};
    const auto queried = GetTokenInformation(token, TokenElevation, &elevation, sizeof elevation, &size);
    CloseHandle(token);
    Assert::IsTrue(queried != 0);
    if (elevation.TokenIsElevated)
    {
        if (_wgetenv(L"DARKHEPHY_QUALIFY_INSTALLER"))
        {
            Assert::Fail(L"Blocked: installer execution fixture requires a non-elevated Windows worker.");
        }

        Assert::Fail(L"[DarkHephy qualification skipped] installer execution fixture requires a non-elevated "
                     L"Windows worker.");
    }
}

struct Child::State
{
    PROCESS_INFORMATION process{};
};

Child::Child(const fs::path &program, std::wstring command) : state(std::make_unique<State>())
{
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    Assert::IsTrue(CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                                  nullptr, nullptr, &startup, &state->process) != 0);
}

unsigned long Child::status() const
{
    Assert::AreEqual(static_cast<DWORD>(WAIT_OBJECT_0), WaitForSingleObject(state->process.hProcess, 12'000));
    DWORD code{};
    Assert::IsTrue(GetExitCodeProcess(state->process.hProcess, &code) != 0);
    return code;
}

void Child::abort() const
{
    Assert::IsTrue(TerminateProcess(state->process.hProcess, ERROR_OPERATION_ABORTED) != 0);
    Assert::AreEqual(static_cast<DWORD>(ERROR_OPERATION_ABORTED), status());
}

Child::~Child()
{
    TerminateProcess(state->process.hProcess, 1);
    WaitForSingleObject(state->process.hProcess, 5'000);
    CloseHandle(state->process.hThread);
    CloseHandle(state->process.hProcess);
}

struct ObservedFixtureProcess::State
{
    HANDLE process;
};

ObservedFixtureProcess::ObservedFixtureProcess(unsigned long id)
    : state(std::make_unique<State>(OpenProcess(SYNCHRONIZE, FALSE, id)))
{
    Assert::IsNotNull(state->process);
}

ObservedFixtureProcess::~ObservedFixtureProcess()
{
    CloseHandle(state->process);
}

void ObservedFixtureProcess::wait_for_exit() const
{
    Assert::AreEqual(static_cast<DWORD>(WAIT_OBJECT_0), WaitForSingleObject(state->process, 8000));
}

void simulate_recovery_after_restart(unsigned long boot_sequence)
{
    HKEY key{};
    constexpr auto recovery_key = L"SOFTWARE\\DarkHephy.ManagedMachine.v1";
    constexpr auto recovery_value = L"Recovery";
    Assert::AreEqual(static_cast<LSTATUS>(ERROR_SUCCESS),
                     RegOpenKeyExW(HKEY_LOCAL_MACHINE, recovery_key, 0,
                                   KEY_QUERY_VALUE | KEY_SET_VALUE | KEY_WOW64_64KEY, &key));
    prep::detail::MachineRecoveryData data{};
    DWORD size = sizeof data;
    const auto read =
        RegQueryValueExW(key, recovery_value, nullptr, nullptr, reinterpret_cast<BYTE *>(data.data()), &size);
    if (read == ERROR_SUCCESS && size == sizeof data)
    {
        data.back() = boot_sequence - 1;
    }

    const auto saved = read == ERROR_SUCCESS && size == sizeof data
                           ? RegSetValueExW(key, recovery_value, 0, REG_BINARY,
                                            reinterpret_cast<const BYTE *>(data.data()), size)
                           : ERROR_INVALID_DATA;
    RegCloseKey(key);
    Assert::AreEqual(static_cast<LSTATUS>(ERROR_SUCCESS), saved);
}
} // namespace tests
