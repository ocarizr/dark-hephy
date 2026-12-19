#include <chrono>
#include <darkhephy/platform_contracts/effects.hpp>
#include <darkhephy/platform_contracts/files.hpp>
#include <darkhephy/platform_contracts/paths.hpp>
#include <darkhephy/platform_contracts/process.hpp>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

#ifdef _WIN32
#include <windows.h>
using ArgumentCharacter = wchar_t;
#define FIXTURE_MAIN wmain
#else
#include <unistd.h>
using ArgumentCharacter = char;
#define FIXTURE_MAIN main
#endif

namespace fs = std::filesystem;
using namespace std::chrono_literals;
using namespace dh;

namespace
{
int delayed_child()
{
    std::ofstream{"descendant-started.txt"} << "started";
    std::this_thread::sleep_for(2s);
    std::ofstream{"escaped.txt"} << "escaped";
    return 0;
}

int spawn_descendant(const fs::path &self)
{
#ifdef _WIN32
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    auto command = L"\"" + self.wstring() + L"\" delay";
    if (!CreateProcessW(self.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup,
                        &child))
    {
        return 1;
    }

    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
#else
    const auto child = fork();
    if (child < 0)
    {
        return 1;
    }

    if (child == 0)
    {
        execl(self.c_str(), self.c_str(), "delay", static_cast<char *>(nullptr));
        _exit(127);
    }
#endif
    return 0;
}

int child(std::span<const std::string> arguments)
{
    std::cout << platform::environment_value("DARKHEPHY_PLATFORM_TEST").value_or("missing") << '\n';
    std::cout << path_utf8(fs::current_path().filename()) << '\n';
    for (const auto &argument : arguments.subspan(1))
    {
        std::cout << argument.size() << ':' << argument << '\n';
    }

    std::cerr << "stderr\n";
    return 47;
}

int verify_files(const fs::path &root)
{
    const auto from = root / "pending";
    const auto to = root / "committed";
    std::ofstream{from} << "new";
    std::ofstream{to} << "old";
    if (!platform::move_file(from, to, false) || platform::read_file(to, "open failed") != "old" ||
        platform::move_file(from, to, true) || platform::read_file(to, "open failed") != "new" ||
        fs::exists(from))
    {
        return 1;
    }

    std::error_code error;
    auto held = platform::ExclusiveFileLock::try_open(root / "lock", error);
    if (!held || error || platform::ExclusiveFileLock::try_open(root / "lock", error) || !error)
    {
        return 1;
    }

    held.reset();
    return platform::ExclusiveFileLock::try_open(root / "lock", error) && !error ? 0 : 1;
}

int verify_launch_failures(const fs::path &self, const fs::path &root)
{
    const platform::ProcessContext context{};
    const std::vector<std::string> args{"success"};
    try
    {
        platform::run_process({root / "missing", args, context});
        return 1;
    }
    catch (const std::runtime_error &error)
    {
        if (!std::string_view(error.what()).starts_with("Could not start"))
        {
            return 1;
        }
    }

    const auto log = root / "recovery.log";
    if (platform::run_process({self, args, context, log, root}) != 0)
    {
        return 1;
    }

    try
    {
        platform::run_process({self, args, context, log, root});
    }
    catch (const std::runtime_error &)
    {
        std::error_code error;
        fs::rename(log, root / "closed.log", error);
        return !error && fs::is_regular_file(root / "closed.log") ? 0 : 1;
    }

    return 1;
}

int exercise(const fs::path &self, const fs::path &root, std::string_view mode)
{
    const platform::ProcessContext inherited{};
    const platform::ProcessContext isolated{{{"DARKHEPHY_PLATFORM_TEST", "child"}}, {}};
    const std::vector<std::string> args{"child", "", "a b", "quoted\"value", "trailing \\", "\xc3\xa9"};
    if (mode == "files")
    {
        return verify_files(root);
    }

    if (mode == "isolation")
    {
        const auto first = platform::run_process({self, args, isolated, root / "override.log", root});
        const auto second = platform::run_process({self, args, inherited, root / "inherited.log", root});
        return first == 47 && second == 47 &&
                       platform::environment_value("DARKHEPHY_PLATFORM_TEST") == "parent"
                   ? 0
                   : 1;
    }

    if (mode == "failures")
    {
        return verify_launch_failures(self, root);
    }

    if (mode == "timeout")
    {
        const std::vector<std::string> delayed{"delay"};
        return platform::run_process({self, delayed, inherited, root / "timed.log", root, 1s}) == 1 ? 0 : 1;
    }

    std::optional<platform::MonotonicClock::time_point> observed;
    const platform::ProcessContext timed{{}, [&] {
                                             if (!observed && fs::exists(root / "descendant-started.txt"))
                                             {
                                                 observed = platform::MonotonicClock::now();
                                             }

                                             return observed &&
                                                    platform::MonotonicClock::now() - *observed > 500ms;
                                         }};
    const std::vector<std::string> descendants{"descendant"};
    try
    {
        platform::run_process({self, descendants, timed, root / "tree.log", root, 5s});
    }
    catch (const std::runtime_error &error)
    {
        return std::string_view(error.what()) == "Run cancelled" ? 0 : 1;
    }

    return 1;
}

int fixture(const std::vector<std::string> &arguments)
{
    if (arguments[1] == "child")
    {
        return child(std::span(arguments).subspan(1));
    }

    if (arguments[1] == "descendant")
    {
        return spawn_descendant(fs::absolute(from_utf8(arguments[0])));
    }

    if (arguments[1] == "success")
    {
        return 0;
    }

    if (arguments[1] == "delay")
    {
        return delayed_child();
    }

    return exercise(fs::absolute(from_utf8(arguments[0])), from_utf8(arguments[2]), arguments[1]);
}
} // namespace

int FIXTURE_MAIN(int argc, ArgumentCharacter **argv)
{
    std::vector<std::string> arguments;
    for (int index = 0; index < argc; ++index)
    {
        arguments.push_back(path_utf8(argv[index]));
    }

    return fixture(arguments);
}
