#include "darkhephy/platform_contracts/publication_paths.hpp"
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <darkhephy/models/legacy/host_target.hpp>
#include <darkhephy/platform_contracts/effects.hpp>
#include <darkhephy/platform_contracts/files.hpp>
#include <darkhephy/platform_contracts/process.hpp>
#include <fcntl.h>
#include <stdexcept>
#include <sys/file.h>
#include <unistd.h>

namespace dh
{
HostTarget current_host_target() noexcept
{
#ifdef __APPLE__
    return HostTarget::MacOS;
#else
    return HostTarget::Linux;
#endif
}
} // namespace dh

namespace fs = std::filesystem;

namespace dh::platform
{
namespace
{
volatile std::sig_atomic_t cancelled = 0;

void cancel(int)
{
    cancelled = 1;
}
} // namespace

void watch_cancellation()
{
    const auto previous = std::signal(SIGINT, cancel);
    if (previous == SIG_ERR)
    {
        throw std::runtime_error("Could not enable run cancellation");
    }

    if (std::signal(SIGTERM, cancel) == SIG_ERR)
    {
        std::signal(SIGINT, previous);
        throw std::runtime_error("Could not enable run cancellation");
    }
}

bool cancellation_requested() noexcept
{
    return cancelled != 0;
}

std::optional<std::string> environment_value(std::string_view name)
{
    if (const auto *value = std::getenv(std::string(name).c_str()))
    {
        return std::string(value);
    }

    return {};
}

std::optional<WindowsExecutable> windows_executable(const std::filesystem::path &)
{
    return {};
}

std::filesystem::path native_path_for_io(const std::filesystem::path &path)
{
    return path;
}

std::string_view executable_suffix()
{
    return "";
}

bool executable_file(const std::filesystem::path &path)
{
    using std::filesystem::perms;
    constexpr auto execute = perms::owner_exec | perms::group_exec | perms::others_exec;
    return (std::filesystem::status(path).permissions() & execute) != perms::none;
}

struct ExclusiveFileLock::State
{
    explicit State(int descriptor) : file(descriptor)
    {
    }

    ~State()
    {
        if (file >= 0)
        {
            close(file);
        }
    }

    int file;
};

ExclusiveFileLock::ExclusiveFileLock(std::unique_ptr<State> state) : state_(std::move(state))
{
}

ExclusiveFileLock::~ExclusiveFileLock() = default;

std::unique_ptr<ExclusiveFileLock> ExclusiveFileLock::try_open(const std::filesystem::path &path,
                                                               std::error_code &error)
{
    auto state =
        std::make_unique<State>(open(path.c_str(), O_RDONLY | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600));
    if (state->file < 0 || flock(state->file, LOCK_EX | LOCK_NB) < 0)
    {
        error = {errno, std::generic_category()};
        return {};
    }

    error.clear();
    return std::unique_ptr<ExclusiveFileLock>(new ExclusiveFileLock(std::move(state)));
}

std::error_code move_file(const std::filesystem::path &from, const std::filesystem::path &to, bool replace)
{
    int result;
    if (replace)
    {
        result = rename(from.c_str(), to.c_str());
    }
    else
    {
#ifdef __APPLE__
        result = renamex_np(from.c_str(), to.c_str(), RENAME_EXCL);
#else
        result = renameat2(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), RENAME_NOREPLACE);
#endif
    }

    if (result < 0)
    {
        return {errno, std::generic_category()};
    }

    return {};
}

void binary_stdout()
{
}

ExclusiveWrite create_exclusive_file(const std::filesystem::path &path, std::string_view bytes)
{
    auto *file = std::fopen(path.c_str(), "wbx");
    if (!file)
    {
        return ExclusiveWrite::CannotCreate;
    }

    const auto written = std::fwrite(bytes.data(), 1, bytes.size(), file);
    const auto closed = std::fclose(file);
    return written == bytes.size() && closed == 0 ? ExclusiveWrite::Complete : ExclusiveWrite::Incomplete;
}

PathKind inspect_path(const fs::path &path)
{
    const auto status = fs::symlink_status(path);
    if (!fs::exists(status))
    {
        return PathKind::Missing;
    }

    if (fs::is_directory(status))
    {
        return PathKind::Directory;
    }

    if (fs::is_regular_file(status))
    {
        return PathKind::File;
    }

    throw std::invalid_argument("Linked or special artifact path: " + generic_path_utf8(path));
}

bool is_share_root(const fs::path &)
{
    return false;
}

bool host_path_less(const fs::path &left, const fs::path &right)
{
    return left < right;
}

void with_session_lock(std::wstring_view, const std::function<void()> &, const std::function<void()> &,
                       std::string_view open_error, std::string_view)
{
    throw std::runtime_error(std::string(open_error));
}

fs::path system_command_interpreter()
{
    return "/bin/sh";
}

bool same_path_component(const fs::path &left, const fs::path &right)
{
    return left == right;
}

} // namespace dh::platform
