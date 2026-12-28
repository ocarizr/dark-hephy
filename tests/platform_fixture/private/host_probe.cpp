#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/files.hpp>
#include <platform_contracts/legacy/paths.hpp>
#include <platform_contracts/process.hpp>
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
    const auto configured = platform::environment_value("DARKHEPHY_PLATFORM_TEST");
    if (!configured)
    {
        return 1;
    }

    std::cout << configured.value_if()->value_or("missing") << '\n';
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
    if (!platform::move_file(from, to, false))
    {
        return 1;
    }

    const auto old = platform::read_file(to, "open failed");
    if (!old || *old.value_if() != "old" || platform::move_file(from, to, true))
    {
        return 1;
    }

    const auto current = platform::read_file(to, "open failed");
    if (!current || *current.value_if() != "new" || fs::exists(from))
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
    const auto abandoned = root / "abandoned.log";
    const auto launch = platform::run_process({root / "missing", args, context, abandoned, root});
    if (!launch.error_if() || launch.error_if()->code != ErrorCode::DependencyFailure ||
        !launch.error_if()->message.starts_with("Could not start") || fs::exists(abandoned))
    {
        return 1;
    }

    const auto log = root / "recovery.log";
    const auto recovery = platform::run_process({self, args, context, log, root});
    if (!recovery || *recovery.value_if() != 0)
    {
        return 1;
    }

    const auto occupied = platform::run_process({self, args, context, log, root});
    std::error_code error;
    fs::rename(log, root / "closed.log", error);
    return occupied.error_if() && !error && fs::is_regular_file(root / "closed.log") ? 0 : 1;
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
        const auto parent = platform::environment_value("DARKHEPHY_PLATFORM_TEST");
        return first && second && *first.value_if() == 47 && *second.value_if() == 47 && parent &&
                       *parent.value_if() == "parent"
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
        const auto timed = platform::run_process({self, delayed, inherited, root / "timed.log", root, 1s});
        return timed.error_if() && timed.error_if()->code == ErrorCode::Unavailable ? 0 : 1;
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
    const auto stopped = platform::run_process({self, descendants, timed, root / "tree.log", root, 5s});
    return stopped.error_if() && stopped.error_if()->code == ErrorCode::Cancelled ? 0 : 1;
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

    if (arguments[1] == "completion")
    {
        const auto root = from_utf8(arguments[2]);
        const auto self = fs::absolute(from_utf8(arguments[0]));
        const std::vector<std::string> descendants{"descendant"};
        const platform::ProcessContext context{};
        const auto finished =
            platform::run_process({self, descendants, context, root / "tree.log", root, 5s});
        return finished && *finished.value_if() == 0 && fs::is_regular_file(root / "escaped.txt") ? 0 : 1;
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
