#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/process.hpp>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

extern char **environ;

namespace dh::platform
{
namespace
{
Error process_error(std::string_view message, int status)
{
    return {ErrorCode::DependencyFailure,
            std::string(message) + " (POSIX error " + std::to_string(status) + ")"};
}

class SpawnActions
{
  public:
    SpawnActions() : status(posix_spawn_file_actions_init(&value))
    {
    }

    SpawnActions(const SpawnActions &) = delete;
    SpawnActions &operator=(const SpawnActions &) = delete;

    ~SpawnActions()
    {
        if (status == 0)
        {
            posix_spawn_file_actions_destroy(&value);
        }
    }

    posix_spawn_file_actions_t value;
    int status;
};

class SpawnGroup
{
  public:
    SpawnGroup() : status(posix_spawnattr_init(&value))
    {
    }

    SpawnGroup(const SpawnGroup &) = delete;
    SpawnGroup &operator=(const SpawnGroup &) = delete;

    ~SpawnGroup()
    {
        if (status == 0)
        {
            posix_spawnattr_destroy(&value);
        }
    }

    posix_spawnattr_t value;
    int status;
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

    Result<bool> poll()
    {
        if (leader_ == 0)
        {
            return Result<bool>::success(true);
        }

        const auto waited = waitpid(leader_, &status_, WNOHANG);
        if (waited == leader_)
        {
            leader_ = 0;
        }
        else if (waited < 0 && errno != EINTR)
        {
            const auto status = errno;
            if (status == ECHILD)
            {
                leader_ = 0;
            }

            return Result<bool>::failure(process_error("Failed waiting for engine", status));
        }

        return Result<bool>::success(leader_ == 0);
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

class ProcessLog
{
  public:
    ~ProcessLog()
    {
        if (descriptor_ >= 0)
        {
            close(descriptor_);
        }
    }

    Result<void> open_log(const std::filesystem::path &log, bool discard)
    {
        const auto mode = discard ? O_WRONLY : O_CREAT | O_EXCL | O_WRONLY;
        descriptor_ = open(discard ? "/dev/null" : log.c_str(), mode | O_CLOEXEC, 0600);
        if (descriptor_ < 0)
        {
            const auto status = errno;
            return Result<void>::failure(
                process_error("Could not configure Unreal process log " + log.native(), status));
        }

        created_ = !discard;
        if (descriptor_ <= STDERR_FILENO)
        {
            const auto duplicate = fcntl(descriptor_, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
            if (duplicate < 0)
            {
                const auto status = errno;
                return Result<void>::failure(
                    process_error("Could not reserve process log descriptor", status));
            }

            close(descriptor_);
            descriptor_ = duplicate;
        }

        return Result<void>::success();
    }

    int descriptor() const
    {
        return descriptor_;
    }

    Error discard(const std::filesystem::path &path, Error error) const
    {
        if (created_ && unlink(path.c_str()) != 0)
        {
            const auto status = errno;
            error.message +=
                "; could not remove the unstarted process log (POSIX error " + std::to_string(status) + ")";
        }

        return error;
    }

  private:
    int descriptor_ = -1;
    bool created_ = false;
};

Result<void> configure_actions(SpawnActions &actions, const ProcessRequest &request, const ProcessLog &log)
{
    if (!request.directory.empty())
    {
        const auto status = change_child_directory(actions.value, request.directory);
        if (status)
        {
            return Result<void>::failure(
                process_error("Could not start " + request.executable.native(), status));
        }
    }

    if (log.descriptor() >= 0)
    {
        for (const auto stream : {STDOUT_FILENO, STDERR_FILENO})
        {
            const auto status = posix_spawn_file_actions_adddup2(&actions.value, log.descriptor(), stream);
            if (status)
            {
                return Result<void>::failure(
                    process_error("Could not configure Unreal process log " + request.log.native(), status));
            }
        }
    }

    if (request.output == ProcessOutput::Discard)
    {
        const auto status =
            posix_spawn_file_actions_addopen(&actions.value, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
        if (status)
        {
            return Result<void>::failure(process_error("Could not discard private process streams", status));
        }
    }

    return Result<void>::success();
}

Result<void> configure_group(SpawnGroup &group)
{
    if (group.status)
    {
        return Result<void>::failure(process_error("Could not initialize process group", group.status));
    }

    auto status = posix_spawnattr_setflags(&group.value, POSIX_SPAWN_SETPGROUP);
    if (!status)
    {
        status = posix_spawnattr_setpgroup(&group.value, 0);
    }

    if (status)
    {
        return Result<void>::failure(process_error("Could not configure process group", status));
    }

    return Result<void>::success();
}

Result<int> wait_for_exit(Child &child, const ProcessRequest &request)
{
    using namespace std::chrono_literals;
    const auto deadline = MonotonicClock::now() + request.timeout;
    const bool supervised = request.context.cancelled || request.timeout.count();
    for (;;)
    {
        if (request.context.cancelled && request.context.cancelled())
        {
            return Result<int>::failure({ErrorCode::Cancelled, "Run cancelled"});
        }

        if (request.timeout.count() && MonotonicClock::now() >= deadline)
        {
            return Result<int>::failure({ErrorCode::Unavailable, "Process timed out"});
        }

        auto polled = child.poll();
        if (auto *error = polled.error_if())
        {
            return Result<int>::failure(std::move(*error));
        }

        if (*polled.value_if() && (child.group_exited() || !supervised))
        {
            return Result<int>::success(child.exit_code());
        }

        std::this_thread::sleep_for(10ms);
    }
}

Result<int> spawn(const ProcessRequest &request, const std::filesystem::path &executable)
{
    std::vector<std::string> arguments{request.executable.native()};
    arguments.insert(arguments.end(), request.arguments.begin(), request.arguments.end());
    auto argv = pointers(arguments);
    auto values = environment_strings(request.context);
    auto environment = pointers(values);
    SpawnActions actions;
    if (actions.status)
    {
        return Result<int>::failure(process_error("Could not initialize Unreal process log", actions.status));
    }

    SpawnGroup group;
    auto grouped = configure_group(group);
    if (auto *error = grouped.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    ProcessLog log;
    const bool discard = request.output == ProcessOutput::Discard;
    if (discard || !request.log.empty())
    {
        auto opened = log.open_log(request.log, discard);
        if (auto *error = opened.error_if())
        {
            return Result<int>::failure(log.discard(request.log, std::move(*error)));
        }
    }

    auto configured = configure_actions(actions, request, log);
    if (auto *error = configured.error_if())
    {
        return Result<int>::failure(log.discard(request.log, std::move(*error)));
    }

    pid_t pid = 0;
    const auto status =
        posix_spawn(&pid, executable.c_str(), &actions.value, &group.value, argv.data(), environment.data());
    if (status)
    {
        return Result<int>::failure(log.discard(
            request.log, process_error("Could not start " + request.executable.native(), status)));
    }

    Child child(pid);
    return wait_for_exit(child, request);
}
} // namespace

Result<int> run_process(const ProcessRequest &request)
{
    if (request.context.cancelled && request.context.cancelled())
    {
        return Result<int>::failure({ErrorCode::Cancelled, "Run cancelled"});
    }

    if (!request.windows_command_tail.empty() || !request.private_response.empty() ||
        request.allow_empty_response || !request.private_input.empty())
    {
        return Result<int>::failure(
            {ErrorCode::InvalidState, "This Unreal invocation mode is unavailable on this host"});
    }

    std::error_code status;
    auto executable = std::filesystem::absolute(request.executable, status);
    if (status)
    {
        return Result<int>::failure(
            process_error("Could not start " + request.executable.native(), status.value()));
    }

    return spawn(request, executable);
}
} // namespace dh::platform
