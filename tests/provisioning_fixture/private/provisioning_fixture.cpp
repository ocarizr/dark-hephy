#include "provisioning_fixture_host.hpp"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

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
    std::ofstream(target / "child-started") << fixture_process_id() << '\n';
    if (mode == L"gated")
    {
        constexpr int poll_ms = 20;
        constexpr int timeout_ms = 30'000;
        for (int elapsed = 0; !fs::exists(target / "allow-finish"); elapsed += poll_ms)
        {
            if (elapsed >= timeout_ms)
            {
                return 9;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(poll_ms));
        }
    }
    else
    {
        std::this_thread::sleep_for(
            std::chrono::milliseconds(mode == L"cancel" ? cancelled_child_delay_ms : child_delay_ms));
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
    if (!launch_managed_fixture_child(executable, managed_child))
    {
        return 5;
    }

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
        return restart_required;
    }

    if (mode == L"reboot_started")
    {
        return restart_initiated;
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

int run_managed_fixture(int argc, wchar_t **argv)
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

        if (!inherited_windows_paths_match())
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

int install_restricted_fixture(const fs::path &target)
{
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
        return restart_required;
    }

    fs::create_directory(target / "include");
    std::ofstream header(target / "include" / "fixture.h");
    header << "#define FIXTURE 1\n";
    header.close();
    if (fs::exists(worker / "hold-installer"))
    {
        std::this_thread::sleep_for(std::chrono::seconds(20));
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

            std::this_thread::sleep_for(std::chrono::milliseconds(poll_ms));
        }
    }

    std::ofstream version(target / "version.txt");
    version << "3.2\n";
    version.close();
    return header && version ? 0 : 4;
}

} // namespace

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 2 && std::wstring_view(argv[1]) == managed_fixture)
    {
        return run_managed_fixture(argc, argv);
    }

    if (argc > 2 && std::wstring_view(argv[2]) == L"-run=DataValidation")
    {
        return observe_environment(argv[1]);
    }

    if (argc != 3 || std::wstring_view(argv[1]) != L"--destination")
    {
        return 2;
    }

    return install_restricted_fixture(argv[2]);
}
