#include <cerrno>
#include <csignal>
#include <darkhephy/platform_contracts/effects.hpp>
#include <darkhephy/platform_contracts/process.hpp>
#include <fcntl.h>
#include <spawn.h>
#include <stdexcept>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

extern char **environ;

namespace dh::platform
{
namespace
{
class SpawnActions
{
  public:
    SpawnActions()
    {
        if (posix_spawn_file_actions_init(&value) != 0)
        {
            throw std::runtime_error("Could not initialize Unreal process log");
        }
    }

    SpawnActions(const SpawnActions &) = delete;
    SpawnActions &operator=(const SpawnActions &) = delete;

    ~SpawnActions()
    {
        posix_spawn_file_actions_destroy(&value);
    }

    posix_spawn_file_actions_t value;
};

class SpawnGroup
{
  public:
    SpawnGroup()
    {
        if (posix_spawnattr_init(&value) != 0)
        {
            throw std::runtime_error("Could not initialize process group");
        }
    }

    SpawnGroup(const SpawnGroup &) = delete;
    SpawnGroup &operator=(const SpawnGroup &) = delete;

    ~SpawnGroup()
    {
        posix_spawnattr_destroy(&value);
    }

    posix_spawnattr_t value;
};

class Child
{
  public:
    explicit Child(pid_t child) : group_(child), leader_(child)
    {
    }

    Child(const Child &) = delete;
    Child &operator=(const Child &) = delete;

    ~Child()
    {
        if (group_ > 0)
        {
            kill(-group_, SIGKILL);
        }

        if (leader_ > 0)
        {
            while (waitpid(leader_, nullptr, 0) < 0 && errno == EINTR)
            {
            }
        }
    }

    bool poll()
    {
        if (leader_ == 0)
        {
            return true;
        }

        const auto waited = waitpid(leader_, &status_, WNOHANG);
        if (waited == leader_)
        {
            leader_ = 0;
        }
        else if (waited < 0 && errno != EINTR)
        {
            if (errno == ECHILD)
            {
                leader_ = 0;
            }

            throw std::runtime_error("Failed waiting for engine");
        }

        return leader_ == 0;
    }

    bool group_exited()
    {
        if (kill(-group_, 0) == -1 && errno == ESRCH)
        {
            group_ = 0;
            return true;
        }

        return false;
    }

    int exit_code() const
    {
        return WIFEXITED(status_) ? WEXITSTATUS(status_) : 1;
    }

  private:
    pid_t group_;
    pid_t leader_;
    int status_ = 0;
};

std::vector<std::string> environment_strings(const ProcessContext &context)
{
    std::vector<std::string> result;
    for (auto entry = environ; context.inherit_environment && *entry; ++entry)
    {
        const std::string_view assignment(*entry);
        if (!context.environment.contains(assignment.substr(0, assignment.find('='))))
        {
            result.emplace_back(assignment);
        }
    }

    for (const auto &[name, value] : context.environment)
    {
        result.push_back(name + '=' + value.native());
    }

    return result;
}

std::vector<char *> pointers(std::vector<std::string> &strings)
{
    std::vector<char *> result;
    for (auto &value : strings)
    {
        result.push_back(value.data());
    }

    result.push_back(nullptr);
    return result;
}

int change_child_directory(posix_spawn_file_actions_t &actions, const std::filesystem::path &directory)
{
#ifdef __APPLE__
    // This spelling supports the macOS 14 deployment target.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
    const auto result = posix_spawn_file_actions_addchdir_np(&actions, directory.c_str());
#ifdef __APPLE__
#pragma clang diagnostic pop
#endif
    return result;
}

void configure_actions(SpawnActions &actions, const ProcessRequest &request)
{
    if (!request.directory.empty() && change_child_directory(actions.value, request.directory) != 0)
    {
        throw std::runtime_error("Could not start " + request.executable.string());
    }

    const bool discard = request.output == ProcessOutput::Discard;
    if (discard || !request.log.empty())
    {
        const auto log =
            discard ? std::filesystem::path("/dev/null") : std::filesystem::absolute(request.log);
        const auto mode = discard ? O_WRONLY : O_CREAT | O_EXCL | O_WRONLY;
        if (posix_spawn_file_actions_addopen(&actions.value, STDOUT_FILENO, log.c_str(), mode, 0600) != 0 ||
            posix_spawn_file_actions_adddup2(&actions.value, STDOUT_FILENO, STDERR_FILENO) != 0 ||
            (discard &&
             posix_spawn_file_actions_addopen(&actions.value, STDIN_FILENO, "/dev/null", O_RDONLY, 0) != 0))
        {
            throw std::runtime_error("Could not configure Unreal process log " + request.log.string());
        }
    }
}

int wait_for_exit(Child &child, const ProcessRequest &request)
{
    using namespace std::chrono_literals;
    const auto deadline = MonotonicClock::now() + request.timeout;
    const bool supervised = request.context.cancelled || request.timeout.count();
    for (;;)
    {
        if (request.context.cancelled && request.context.cancelled())
        {
            throw std::runtime_error("Run cancelled");
        }

        if (request.timeout.count() && MonotonicClock::now() >= deadline)
        {
            return 1;
        }

        if (child.poll() && (child.group_exited() || !supervised))
        {
            return child.exit_code();
        }

        std::this_thread::sleep_for(10ms);
    }
}
} // namespace

int run_process(const ProcessRequest &request)
{
    if (request.context.cancelled && request.context.cancelled())
    {
        throw std::runtime_error("Run cancelled");
    }

    if (!request.windows_command_tail.empty() || !request.private_response.empty() ||
        request.allow_empty_response || !request.private_input.empty())
    {
        throw std::logic_error("This Unreal invocation mode is unavailable on this host");
    }

    std::vector<std::string> arguments{request.executable.string()};
    arguments.insert(arguments.end(), request.arguments.begin(), request.arguments.end());
    auto argv = pointers(arguments);
    auto values = environment_strings(request.context);
    auto environment = pointers(values);
    SpawnActions actions;
    configure_actions(actions, request);
    SpawnGroup group;
    if (posix_spawnattr_setflags(&group.value, POSIX_SPAWN_SETPGROUP) != 0 ||
        posix_spawnattr_setpgroup(&group.value, 0) != 0)
    {
        throw std::runtime_error("Could not configure process group");
    }

    pid_t pid = 0;
    const auto exe = std::filesystem::absolute(request.executable);
    if (posix_spawn(&pid, exe.c_str(), &actions.value, &group.value, argv.data(), environment.data()) != 0)
    {
        throw std::runtime_error("Could not start " + request.executable.string());
    }

    Child child(pid);
    return wait_for_exit(child, request);
}
} // namespace dh::platform
