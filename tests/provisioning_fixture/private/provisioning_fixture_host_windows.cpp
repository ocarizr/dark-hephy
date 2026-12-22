#define NOMINMAX
#include "provisioning_fixture_host.hpp"
#include <cstdlib>
#include <filesystem>
#include <string>
#include <windows.h>

namespace fs = std::filesystem;

unsigned long fixture_process_id()
{
    return GetCurrentProcessId();
}

bool launch_managed_fixture_child(const wchar_t *executable, std::wstring_view child_argument)
{
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION child{};
    auto command = std::wstring(GetCommandLineW()) + L" " + std::wstring(child_argument);
    if (!CreateProcessW(executable, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                        nullptr, &startup, &child))
    {
        return false;
    }

    CloseHandle(child.hProcess);
    CloseHandle(child.hThread);
    return true;
}

bool inherited_windows_paths_match()
{
    wchar_t windows[MAX_PATH]{};
    const auto *drive = _wgetenv(L"SystemDrive");
    const auto *shell = _wgetenv(L"ComSpec");
    return GetSystemWindowsDirectoryW(windows, MAX_PATH) && drive && shell &&
           fs::path(windows).root_name() == fs::path(drive) &&
           fs::path(windows) / "System32" / "cmd.exe" == fs::path(shell);
}
