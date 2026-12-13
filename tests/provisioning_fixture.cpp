#define NOMINMAX
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <windows.h>

namespace fs = std::filesystem;

namespace
{
constexpr std::wstring_view managed_fixture = L"--managed-fixture";
constexpr std::wstring_view managed_child = L"--managed-child";
constexpr std::wstring_view expected_argument = L"spaces \"quote\" & %literal% \\";
constexpr auto child_delay_ms = 300;
constexpr auto cancelled_child_delay_ms = 3000;

int install_fixture(const fs::path &target, std::wstring_view mode)
{
    std::ofstream(target / "child-started") << GetCurrentProcessId() << '\n';
    if (mode == L"gated")
    {
        constexpr DWORD poll_ms = 20;
        constexpr DWORD timeout_ms = 30'000;
        for (DWORD elapsed = 0; !fs::exists(target / "allow-finish"); elapsed += poll_ms)
        {
            if (elapsed >= timeout_ms)
            {
                return 9;
            }

            Sleep(poll_ms);
        }
    }
    else
    {
        Sleep(mode == L"cancel" ? cancelled_child_delay_ms : child_delay_ms);
    }

    if (mode == L"missing")
    {
        return 0;
    }

    fs::create_directory(target / "include");
    std::ofstream(target / "include" / "fixture.h") << "#define FIXTURE 1\n";
    std::ofstream version(target / "version.txt");
    version << "3.2\n";
    return version ? 0 : 4;
}

int start_fixture_child(const wchar_t *executable, std::wstring_view mode)
{
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION child{};
    auto command = std::wstring(GetCommandLineW()) + L" " + std::wstring(managed_child);
    if (!CreateProcessW(executable, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                        nullptr, &startup, &child))
    {
        return 5;
    }

    CloseHandle(child.hProcess);
    CloseHandle(child.hThread);
    std::cout << "controlled managed installer\n";
    std::cerr << "controlled installer stderr\n";
    if (mode == L"noisy")
    {
        std::cout << std::string(65536, 'x') << '\n';
    }

    if (mode == L"fail")
    {
        return 23;
    }

    if (mode == L"restart")
    {
        return ERROR_SUCCESS_REBOOT_REQUIRED;
    }

    if (mode == L"reboot_started")
    {
        return ERROR_SUCCESS_REBOOT_INITIATED;
    }

    return 0;
}

int observe_environment(const std::filesystem::path &project)
{
    std::ofstream child(project.parent_path() / "engine-visited.txt", std::ios::binary);
    for (const auto *name : {L"DARKHEPHY_TOOL_COMPILER", L"DARKHEPHY_SDK_CONSOLE", L"DARKHEPHY_SDK_UNRELATED",
                             L"ENV07_INHERITED"})
    {
        if (const auto *value = _wgetenv(name))
        {
            const auto path = std::filesystem::path(value).generic_u8string();
            child.write(reinterpret_cast<const char *>(path.data()),
                        static_cast<std::streamsize>(path.size()));
        }

        child << '\n';
    }

    child.close();
    return child ? 0 : 1;
}
} // namespace

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 2 && std::wstring_view(argv[1]) == managed_fixture)
    {
        if (argc < 5 || argv[4] != expected_argument || _wgetenv(L"DARKHEPHY_UNTRUSTED_FIXTURE"))
        {
            return 6;
        }

        if (std::wstring_view(argv[3]) == L"windows-folders")
        {
            for (const auto *name :
                 {L"ALLUSERSPROFILE", L"APPDATA", L"CommonProgramFiles", L"CommonProgramFiles(x86)",
                  L"CommonProgramW6432", L"LOCALAPPDATA", L"ProgramData", L"ProgramW6432", L"ProgramFiles",
                  L"ProgramFiles(x86)", L"USERPROFILE"})
            {
                const auto *data = _wgetenv(name);
                if (!data || !fs::path(data).is_absolute() || !fs::is_directory(data))
                {
                    std::wcerr << L"Missing or invalid installer directory for " << name << L'\n';
                    return 8;
                }
            }

            wchar_t windows[MAX_PATH]{};
            const auto *drive = _wgetenv(L"SystemDrive");
            const auto *shell = _wgetenv(L"ComSpec");
            if (!GetSystemWindowsDirectoryW(windows, MAX_PATH) || !drive || !shell ||
                fs::path(windows).root_name() != fs::path(drive) ||
                fs::path(windows) / "System32" / "cmd.exe" != fs::path(shell))
            {
                std::cerr << "Missing or invalid installer system drive or command shell\n";
                return 8;
            }
        }

        if (argc == 6 && argv[5] == managed_child)
        {
            return install_fixture(argv[2], argv[3]);
        }

        return argc == 5 ? start_fixture_child(argv[0], argv[3]) : 7;
    }

    if (argc > 2 && std::wstring_view(argv[2]) == L"-run=DataValidation")
    {
        return observe_environment(argv[1]);
    }

    if (argc != 3 || std::wstring_view(argv[1]) != L"--destination")
    {
        return 2;
    }

    const fs::path target(argv[2]);
    const auto kind = target.parent_path().parent_path().parent_path();
    const auto worker = kind.parent_path().parent_path();
    // The harness owns this directory. Even a failed restriction test is isolated.
    std::ofstream outside(worker / "unexpected-write.txt");
    if (outside)
    {
        return 3;
    }

    if (fs::exists(worker / "fail-installer"))
    {
        return 3010;
    }

    fs::create_directory(target / "include");
    std::ofstream header(target / "include" / "fixture.h");
    header << "#define FIXTURE 1\n";
    header.close();
    if (fs::exists(worker / "hold-installer"))
    {
        Sleep(20'000);
    }

    if (fs::exists(worker / "gate-installer"))
    {
        const auto release = worker / "release-installer";
        constexpr auto poll_ms = 20;
        constexpr auto timeout_ms = 15'000;
        for (int elapsed = 0; !fs::exists(release); elapsed += poll_ms)
        {
            if (elapsed >= timeout_ms)
            {
                return 5;
            }

            Sleep(poll_ms);
        }
    }

    std::ofstream version(target / "version.txt");
    version << "3.2\n";
    version.close();
    return header && version ? 0 : 4;
}
