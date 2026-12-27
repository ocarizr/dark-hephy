#include "workspace_inputs.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/process.hpp>
#include <set>
#include <vector>

namespace dh::source_control
{
namespace
{
namespace fs = std::filesystem;
using namespace git_detail;

struct ObservationDirectory
{
    fs::path path;

    ~ObservationDirectory()
    {
        if (!path.empty())
        {
            std::error_code ignored;
            fs::remove_all(path, ignored);
        }
    }

    Result<Cleanliness> finish(Result<Cleanliness> evidence)
    {
        std::error_code status;
        fs::remove_all(path, status);
        path.clear();
        if (!status)
        {
            return evidence;
        }

        auto cleanup = git_detail::metadata_error("Cannot remove Git observation scratch", status);
        if (auto *error = evidence.error_if())
        {
            error->message += "; " + cleanup.message;
            return evidence;
        }

        return Result<Cleanliness>::failure(std::move(cleanup));
    }
};

struct GitStatusQuery
{
    const fs::path &git;
    const fs::path &root;
    const git_detail::Repository &repository;
    std::string_view revision;
    unsigned nesting;
};

Result<Cleanliness> status(const GitStatusQuery &query);

Result<Cleanliness> observe_submodule_revision(const GitStatusQuery &query, const fs::path &root,
                                               std::string_view expected)
{
    auto observed = git_head_revision(root);
    if (auto *failure = observed.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*failure));
    }

    const auto &revision = *observed.value_if();
    if (!revision)
    {
        return Result<Cleanliness>::success(Cleanliness::Unknown);
    }

    if (*revision != expected)
    {
        return Result<Cleanliness>::success(Cleanliness::Dirty);
    }

    auto repository = git_detail::repository(root);
    if (auto *failure = repository.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*failure));
    }

    if (!*repository.value_if())
    {
        return Result<Cleanliness>::success(Cleanliness::Unknown);
    }

    return status({query.git, root, **repository.value_if(), *revision, query.nesting + 1});
}

Result<Cleanliness> inspect_submodule(const GitStatusQuery &query, std::string_view path,
                                      std::string_view expected)
{
    auto relative = platform::path_from_utf8(path);
    if (auto *error = relative.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    const auto directory = query.root / *relative.value_if();
    std::error_code error;
    const auto info = fs::status(directory, error);
    if (error == std::errc::no_such_file_or_directory)
    {
        return Result<Cleanliness>::success(Cleanliness::Dirty);
    }

    if (error)
    {
        return Result<Cleanliness>::failure(
            git_detail::metadata_error("Cannot inspect Git submodule", error));
    }

    if (fs::is_directory(info) && fs::is_empty(directory, error))
    {
        return Result<Cleanliness>::success(Cleanliness::Clean);
    }

    if (error)
    {
        return Result<Cleanliness>::failure(
            git_detail::metadata_error("Cannot inspect Git submodule contents", error));
    }

    const auto root = fs::canonical(directory, error);
    if (error)
    {
        return Result<Cleanliness>::failure(
            git_detail::metadata_error("Cannot resolve Git submodule", error));
    }

    auto marker = git_detail::entry_exists(root / ".git");
    if (auto *failure = marker.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*failure));
    }

    if (root != directory || !*marker.value_if() || query.nesting >= 8)
    {
        return Result<Cleanliness>::success(Cleanliness::Unknown);
    }

    return observe_submodule_revision(query, root, expected);
}

Result<Cleanliness> index_and_submodules(const GitStatusQuery &query,
                                         const std::vector<std::string_view> &entries)
{
    auto result = Cleanliness::Clean;
    for (const auto row : entries)
    {
        if (!row.starts_with("H "))
        {
            result = Cleanliness::Unknown;
            continue;
        }

        if (row.starts_with("H 160000 "))
        {
            const auto tab = row.find('\t');
            const auto hash_end = row.find(' ', 9);
            if (tab == row.npos || hash_end >= tab)
            {
                result = Cleanliness::Unknown;
                continue;
            }

            auto state = inspect_submodule(query, row.substr(tab + 1), row.substr(9, hash_end - 9));
            if (!state || *state.value_if() == Cleanliness::Dirty)
            {
                return state;
            }

            if (*state.value_if() == Cleanliness::Unknown)
            {
                result = Cleanliness::Unknown;
            }
        }
    }

    return Result<Cleanliness>::success(result);
}

Result<void> populate_scratch(const fs::path &scratch, const GitStatusQuery &query)
{
    std::error_code status;
    for (const auto *directory : {"refs", "info", "objects"})
    {
        if (!fs::create_directory(scratch / directory, status))
        {
            return Result<void>::failure(
                git_detail::metadata_error("Cannot populate Git observation scratch", status));
        }
    }

    auto head = write_scratch(scratch / "HEAD", std::string(query.revision) + '\n');
    if (!head)
    {
        return head;
    }

    const auto original = query.repository.directory / "index";
    const auto index = scratch / "index";
    auto copied = copy_scratch(original, index);
    if (!copied)
    {
        return copied;
    }

    const auto time = fs::last_write_time(original, status);
    if (!status)
    {
        fs::last_write_time(index, time, status);
    }

    if (status)
    {
        return Result<void>::failure(
            git_detail::metadata_error("Cannot preserve Git index timestamp", status));
    }

    for (const auto *relative : {"info/exclude", "info/attributes"})
    {
        auto entry = copy_if_present(query.repository.common / relative, scratch / relative);
        if (!entry)
        {
            return entry;
        }
    }

    return Result<void>::success();
}

Result<platform::ProcessContext> observation_context(const fs::path &scratch, const GitStatusQuery &query)
{
    std::error_code status;
    auto objects = fs::canonical(query.repository.common / "objects", status);
    if (status)
    {
        return Result<platform::ProcessContext>::failure(
            git_detail::metadata_error("Cannot resolve Git object directory", status));
    }

    platform::ProcessContext context{.environment = {{"GIT_CONFIG_NOSYSTEM", "1"},
                                                     {"GIT_CONFIG_GLOBAL", scratch / "disabled-config"},
                                                     {"GIT_ATTR_NOSYSTEM", "1"},
                                                     {"GIT_TERMINAL_PROMPT", "0"},
                                                     {"GIT_NO_LAZY_FETCH", "1"},
                                                     {"GIT_OPTIONAL_LOCKS", "0"},
                                                     {"GIT_OBJECT_DIRECTORY", std::move(objects)},
                                                     {"GIT_EXEC_PATH", query.git.parent_path()},
                                                     {"HOME", scratch},
                                                     {"XDG_CONFIG_HOME", scratch},
                                                     {"LC_ALL", "C"}},
                                     .cancelled = {},
                                     .inherit_environment = false};
    auto system = platform::environment_value("SystemRoot");
    if (auto *error = system.error_if())
    {
        return Result<platform::ProcessContext>::failure(std::move(*error));
    }

    if (*system.value_if())
    {
        auto path = platform::path_from_utf8(**system.value_if());
        if (auto *error = path.error_if())
        {
            return Result<platform::ProcessContext>::failure(std::move(*error));
        }

        context.environment.emplace("SystemRoot", std::move(*path.value_if()));
    }

    return Result<platform::ProcessContext>::success(std::move(context));
}

Result<std::vector<std::string>> observation_arguments(const fs::path &scratch, const fs::path &root)
{
    std::vector<std::string> args{"--no-optional-locks", "--no-pager"};
    for (const auto &[prefix, path] : {std::pair{"--git-dir=", scratch}, std::pair{"--work-tree=", root}})
    {
        auto text = platform::path_to_utf8(path);
        if (auto *error = text.error_if())
        {
            return Result<std::vector<std::string>>::failure(std::move(*error));
        }

        args.push_back(prefix + *text.value_if());
    }

    auto hooks = platform::path_to_utf8(scratch / "disabled-hooks");
    if (auto *error = hooks.error_if())
    {
        return Result<std::vector<std::string>>::failure(std::move(*error));
    }

    args.insert(args.end(), {"-c", "core.fsmonitor=false", "-c", "core.untrackedCache=false", "-c",
                             "core.hooksPath=" + *hooks.value_if(), "-c", "core.quotePath=false", "-c",
                             "protocol.allow=never"});
    return Result<std::vector<std::string>>::success(std::move(args));
}

Result<Cleanliness> worktree(const GitStatusQuery &query, const fs::path &scratch,
                             const platform::ProcessContext &context, std::vector<std::string> arguments,
                             const std::set<std::string> &filters)
{
    const auto prefix = arguments.size();
    arguments.insert(arguments.end(), {"ls-files", "-v", "--stage", "-z"});
    auto index = checked_output(query.git, context, scratch / "index.log", arguments);
    if (auto *error = index.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    auto indexed = records(*index.value_if());
    if (auto *error = indexed.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    arguments.resize(prefix);
    auto attributes = verify_attributes(query.git, scratch, context, arguments, filters, *indexed.value_if());
    if (auto *error = attributes.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    arguments.insert(arguments.end(), {"status", "--porcelain=v1", "-z", "--untracked-files=all",
                                       "--ignore-submodules=all", "--no-renames"});
    auto changes = checked_output(query.git, context, scratch / "status.log", arguments);
    if (auto *error = changes.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    auto entries = records(*changes.value_if());
    if (auto *error = entries.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    if (!entries.value_if()->empty())
    {
        const auto invalid = std::ranges::any_of(
            *entries.value_if(), [](auto entry) { return entry.size() < 4 || entry[2] != ' '; });
        return Result<Cleanliness>::success(invalid ? Cleanliness::Unknown : Cleanliness::Dirty);
    }

    return index_and_submodules(query, *indexed.value_if());
}

Result<Cleanliness> observe(const GitStatusQuery &query, const fs::path &scratch)
{
    auto prepared = populate_scratch(scratch, query);
    if (auto *error = prepared.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    auto context = observation_context(scratch, query);
    if (auto *error = context.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    auto arguments = observation_arguments(scratch, query.root);
    if (auto *error = arguments.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    auto &args = *arguments.value_if();
    auto filters = configure_observation(query.git, scratch, query.root, query.repository.directory,
                                         *context.value_if(), args);
    if (auto *error = filters.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    const auto prefix = args.size();
    args.insert(args.end(), {"diff", "--cached", "--raw", "-z", "--no-ext-diff", "--no-textconv",
                             "--ignore-submodules=none", "--no-renames"});
    auto staged = checked_output(query.git, *context.value_if(), scratch / "staged.log", args);
    if (auto *error = staged.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    if (!staged.value_if()->empty())
    {
        auto rows = records(*staged.value_if());
        if (auto *error = rows.error_if())
        {
            return Result<Cleanliness>::failure(std::move(*error));
        }

        const auto &entries = *rows.value_if();
        return Result<Cleanliness>::success(entries.size() % 2 == 0 && entries.front().starts_with(':')
                                                ? Cleanliness::Dirty
                                                : Cleanliness::Unknown);
    }

    args.resize(prefix);
    return worktree(query, scratch, *context.value_if(), std::move(args), *filters.value_if());
}

Result<Cleanliness> status(const GitStatusQuery &query)
{
    auto worktree_config = git_detail::entry_exists(query.repository.directory / "config.worktree");
    if (auto *error = worktree_config.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    if (*worktree_config.value_if())
    {
        return Result<Cleanliness>::success(Cleanliness::Unknown);
    }

    auto reserved = reserve_observation_directory(query.root);
    if (auto *error = reserved.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    ObservationDirectory temporary{std::move(*reserved.value_if())};
    return temporary.finish(observe(query, temporary.path));
}

using IndexStamp = std::pair<std::uintmax_t, fs::file_time_type>;

Result<IndexStamp> index_stamp(const fs::path &index)
{
    std::error_code status;
    const auto size = fs::file_size(index, status);
    if (status)
    {
        return Result<IndexStamp>::failure(metadata_error("Cannot inspect Git index size", status));
    }

    const auto time = fs::last_write_time(index, status);
    if (status)
    {
        return Result<IndexStamp>::failure(metadata_error("Cannot inspect Git index timestamp", status));
    }

    return Result<IndexStamp>::success(size, time);
}

Result<Cleanliness> stable_status(const GitStatusQuery &query)
{
    const auto index = query.repository.directory / "index";
    auto before = index_stamp(index);
    if (auto *error = before.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    auto observed = status(query);
    if (!observed)
    {
        return observed;
    }

    auto after = index_stamp(index);
    if (auto *error = after.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    auto revision = git_head_revision(query.root);
    if (auto *error = revision.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    if (*before.value_if() != *after.value_if() || *revision.value_if() != query.revision)
    {
        return Result<Cleanliness>::success(Cleanliness::Unknown);
    }

    return observed;
}

Result<Cleanliness> observe_workspace(const fs::path &root, const fs::path &executable,
                                      std::string_view revision)
{
    if (!executable.is_absolute())
    {
        return Result<Cleanliness>::success(Cleanliness::Unknown);
    }

    auto runnable = platform::executable_file(executable);
    if (auto *error = runnable.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    if (!*runnable.value_if())
    {
        return Result<Cleanliness>::success(Cleanliness::Unknown);
    }

    std::error_code status;
    const auto workspace = fs::canonical(root, status);
    if (status)
    {
        return Result<Cleanliness>::failure(metadata_error("Cannot resolve Git workspace", status));
    }

    const auto git = fs::canonical(executable, status);
    if (status)
    {
        return Result<Cleanliness>::failure(metadata_error("Cannot resolve Git executable", status));
    }

    const auto relative = git.lexically_relative(workspace);
    if (!relative.empty() && *relative.begin() != "..")
    {
        return Result<Cleanliness>::success(Cleanliness::Unknown);
    }

    auto repo = repository(root);
    if (auto *error = repo.error_if())
    {
        return Result<Cleanliness>::failure(std::move(*error));
    }

    if (!*repo.value_if())
    {
        return Result<Cleanliness>::success(Cleanliness::Unknown);
    }

    return stable_status({git, workspace, **repo.value_if(), revision, 0});
}
} // namespace

GitWorkspace inspect_git_workspace(const fs::path &root, const fs::path &executable)
{
    GitWorkspace result;
    auto revision = git_head_revision(root);
    if (auto *error = revision.error_if())
    {
        result.observation_error = std::move(*error);
        return result;
    }

    result.revision = std::move(*revision.value_if());
    if (result.revision)
    {
        auto observed = observe_workspace(root, executable, *result.revision);
        if (auto *error = observed.error_if())
        {
            result.observation_error = std::move(*error);
        }
        else
        {
            result.cleanliness = *observed.value_if();
        }
    }

    return result;
}
} // namespace dh::source_control
