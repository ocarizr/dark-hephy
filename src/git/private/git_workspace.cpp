#include "git_metadata.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <darkhephy/platform_contracts/effects.hpp>
#include <darkhephy/platform_contracts/files.hpp>
#include <darkhephy/platform_contracts/paths.hpp>
#include <darkhephy/platform_contracts/process.hpp>
#include <random>
#include <set>
#include <vector>

namespace dh::source_control
{
namespace
{
namespace fs = std::filesystem;
using namespace std::chrono_literals;
using namespace std::string_view_literals;

class ObservationDirectory
{
  public:
    explicit ObservationDirectory(const fs::path &workspace)
    {
        const auto temp = fs::canonical(fs::temp_directory_path());
        const auto relative = temp.lexically_relative(workspace);
        if (!relative.empty() && (relative == "." || *relative.begin() != ".."))
        {
            throw std::runtime_error("Git observation scratch is inside the workspace");
        }

        std::random_device random;
        const auto candidate =
            temp / ("darkhephy-git-" + std::to_string(random()) + "-" + std::to_string(random()));
        if (!fs::create_directory(candidate))
        {
            throw std::runtime_error("Cannot reserve Git observation scratch");
        }

        path = candidate;
    }

    ~ObservationDirectory()
    {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }

    fs::path path;
};

std::string checked_output(const fs::path &git, const platform::ProcessContext &context, const fs::path &log,
                           std::span<const std::string> arguments)
{
    if (platform::run_process({git, arguments, context, log, git.parent_path(), 8s}) != 0 ||
        fs::file_size(log) > 32 * 1024 * 1024)
    {
        throw std::runtime_error("Git observation command did not complete");
    }

    return platform::read_file(log, "Cannot read Git observation");
}

void copy_if_present(const fs::path &from, const fs::path &to)
{
    if (fs::exists(fs::symlink_status(from)))
    {
        fs::copy_file(from, to);
    }
}

void write_scratch(const fs::path &path, std::string_view bytes)
{
    if (platform::create_exclusive_file(path, bytes) != platform::ExclusiveWrite::Complete)
    {
        throw std::runtime_error("Cannot write Git observation scratch");
    }
}

std::vector<std::string_view> records(std::string_view output)
{
    std::vector<std::string_view> result;
    while (!output.empty())
    {
        const auto end = output.find('\0');
        if (end == output.npos || end == 0)
        {
            throw std::runtime_error("Malformed Git observation");
        }

        result.push_back(output.substr(0, end));
        output.remove_prefix(end + 1);
    }

    return result;
}

fs::path default_ignore_file(const platform::ProcessContext &context)
{
    const auto &environment = context.environment;
    if (const auto config = environment.find("XDG_CONFIG_HOME"); config != environment.end())
    {
        return config->second / "git/ignore";
    }

    for (const auto *key : {"HOME", "USERPROFILE"})
    {
        if (const auto home = environment.find(key); home != environment.end())
        {
            return home->second / ".config/git/ignore";
        }
    }

    return {};
}

platform::ProcessContext config_environment(const platform::ProcessContext &context)
{
    auto settings_context = context;
    auto &environment = settings_context.environment;
    for (const auto *name :
         {"GIT_CONFIG_NOSYSTEM", "GIT_CONFIG_GLOBAL", "HOME", "XDG_CONFIG_HOME", "GIT_OBJECT_DIRECTORY"})
    {
        environment.erase(name);
    }

    for (const auto *name : {"HOME", "USERPROFILE", "XDG_CONFIG_HOME"})
    {
        if (const auto value = platform::environment_value(name))
        {
            environment.emplace(name, from_utf8(*value));
        }
    }

    return settings_context;
}

fs::path configured_ignore_file(const fs::path &root, std::string_view row, size_t split)
{
    if (split == row.npos || row.substr(split + 1).starts_with('~'))
    {
        throw std::runtime_error("Cannot resolve Git workspace exclude file");
    }

    return root / from_utf8(row.substr(split + 1));
}

std::set<std::string> configure_observation(const fs::path &git, const fs::path &scratch,
                                            const fs::path &root, const fs::path &config,
                                            const platform::ProcessContext &context,
                                            std::vector<std::string> &arguments)
{
    const auto settings_context = config_environment(context);
    // Config enumeration does not run filters, hooks, or repository commands.
    const std::string query[]{"--git-dir=" + path_utf8(config), "config", "--no-includes", "--null",
                              "--list"};
    const auto values = checked_output(git, settings_context, scratch / "config.log", query);
    auto ignore = default_ignore_file(settings_context);
    std::set<std::string> filters;
    for (const auto row : records(values))
    {
        const auto split = row.find('\n');
        const auto key = row.substr(0, split);
        constexpr std::array settings{"core.filemode"sv, "core.ignorecase"sv, "core.symlinks"sv,
                                      "core.autocrlf"sv, "core.eol"sv,        "core.precomposeunicode"sv};
        if (std::ranges::find(settings, key) != settings.end())
        {
            if (split == row.npos)
            {
                throw std::runtime_error("Git workspace setting has no value");
            }

            arguments.insert(arguments.end(),
                             {"-c", std::string(key) + '=' + std::string(row.substr(split + 1))});
        }
        else if (key == "core.excludesfile")
        {
            ignore = configured_ignore_file(root, row, split);
        }
        else if (key.starts_with("filter.") && key.rfind('.') > 6)
        {
            filters.emplace(key.substr(7, key.rfind('.') - 7));
        }
        else if ((key.starts_with("extensions.") && key != "extensions.worktreeconfig") ||
                 key.starts_with("include") || key == "core.sparsecheckout" || key == "core.attributesfile" ||
                 (key == "core.repositoryformatversion" && row != "core.repositoryformatversion\n0"))
        {
            throw std::runtime_error("Git workspace configuration requires unsupported observation inputs");
        }
    }

    if (!ignore.empty())
    {
        const auto excludes = scratch / "global-ignore";
        copy_if_present(ignore, excludes);
        arguments.insert(arguments.end(), {"-c", "core.excludesFile=" + path_utf8(excludes)});
    }

    return filters;
}

void verify_attributes(const fs::path &git, const fs::path &scratch, const platform::ProcessContext &context,
                       std::vector<std::string> arguments, const std::set<std::string> &filters,
                       const std::vector<std::string_view> &index)
{
    if (filters.empty())
    {
        return;
    }

    arguments.insert(arguments.end(), {"check-attr", "-z", "filter", "--"});
    const auto prefix = arguments.size();
    size_t batch = 0;
    size_t length = 0;
    const auto check = [&] {
        if (arguments.size() > prefix)
        {
            const auto response = checked_output(
                git, context, scratch / ("attributes-" + std::to_string(batch++) + ".log"), arguments);
            const auto fields = records(response);
            const auto count = arguments.size() - prefix;
            if (fields.size() != 3 * count)
            {
                throw std::runtime_error("Incomplete Git attribute evidence");
            }

            for (size_t row = 0; row < count; ++row)
            {
                if (fields[row * 3 + 1] != "filter" || filters.contains(std::string(fields[row * 3 + 2])))
                {
                    throw std::runtime_error("Git cleanliness requires an external filter");
                }
            }

            arguments.resize(prefix);
            length = 0;
        }
    };
    for (const auto row : index)
    {
        const auto tab = row.find('\t');
        if (tab == row.npos)
        {
            throw std::runtime_error("Malformed Git index entry");
        }

        const auto path = row.substr(tab + 1);
        if (length + path.size() > 8000)
        {
            check();
        }

        length += path.size() + 3;
        arguments.emplace_back(path);
    }

    check();
}

struct GitStatusQuery
{
    const fs::path &git;
    const fs::path &root;
    const git_detail::Repository &repository;
    std::string_view revision;
    unsigned nesting;
};

Cleanliness status(const GitStatusQuery &query);

Cleanliness inspect_submodule(const GitStatusQuery &query, std::string_view path, std::string_view expected)
{
    const auto directory = query.root / from_utf8(path);
    if (!fs::exists(directory))
    {
        return Cleanliness::Dirty;
    }

    if (fs::is_directory(directory) && fs::is_empty(directory))
    {
        return Cleanliness::Clean;
    }

    const auto root = fs::canonical(directory);
    if (root != directory || !fs::exists(fs::symlink_status(root / ".git")) || query.nesting >= 8)
    {
        return Cleanliness::Unknown;
    }

    const auto revision = git_head_revision(root);
    if (!revision)
    {
        return Cleanliness::Unknown;
    }

    if (*revision != expected)
    {
        return Cleanliness::Dirty;
    }

    return status({query.git, root, git_detail::repository(root), *revision, query.nesting + 1});
}

Cleanliness index_and_submodules(const GitStatusQuery &query, std::string_view output)
{
    auto result = Cleanliness::Clean;
    for (const auto row : records(output))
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
            const auto state =
                tab == row.npos || hash_end >= tab
                    ? Cleanliness::Unknown
                    : inspect_submodule(query, row.substr(tab + 1), row.substr(9, hash_end - 9));
            if (state == Cleanliness::Dirty)
            {
                return state;
            }

            if (state == Cleanliness::Unknown)
            {
                result = state;
            }
        }
    }

    return result;
}

Cleanliness status(const GitStatusQuery &query)
{
    const auto &git = query.git;
    const auto &root = query.root;
    const auto &repo = query.repository;
    const auto revision = query.revision;
    if (fs::exists(fs::symlink_status(repo.directory / "config.worktree")))
    {
        return Cleanliness::Unknown;
    }

    const ObservationDirectory temporary(root);
    const auto &scratch = temporary.path;
    fs::create_directory(scratch / "refs");
    fs::create_directory(scratch / "info");
    fs::create_directory(scratch / "objects");
    write_scratch(scratch / "HEAD", std::string(revision) + '\n');
    const auto original_index = repo.directory / "index";
    fs::copy_file(original_index, scratch / "index");
    fs::last_write_time(scratch / "index", fs::last_write_time(original_index));
    copy_if_present(repo.common / "info/exclude", scratch / "info/exclude");
    copy_if_present(repo.common / "info/attributes", scratch / "info/attributes");

    platform::ProcessContext context{
        .environment = {{"GIT_CONFIG_NOSYSTEM", "1"},
                        {"GIT_CONFIG_GLOBAL", scratch / "disabled-config"},
                        {"GIT_ATTR_NOSYSTEM", "1"},
                        {"GIT_TERMINAL_PROMPT", "0"},
                        {"GIT_NO_LAZY_FETCH", "1"},
                        {"GIT_OPTIONAL_LOCKS", "0"},
                        {"GIT_OBJECT_DIRECTORY", fs::canonical(repo.common / "objects")},
                        {"GIT_EXEC_PATH", git.parent_path()},
                        {"HOME", scratch},
                        {"XDG_CONFIG_HOME", scratch},
                        {"LC_ALL", "C"}},
        .cancelled = {},
        .inherit_environment = false};
    if (const auto system = platform::environment_value("SystemRoot"))
    {
        context.environment.emplace("SystemRoot", from_utf8(*system));
    }

    std::vector<std::string> arguments{"--no-optional-locks",
                                       "--no-pager",
                                       "--git-dir=" + path_utf8(scratch),
                                       "--work-tree=" + path_utf8(root),
                                       "-c",
                                       "core.fsmonitor=false",
                                       "-c",
                                       "core.untrackedCache=false",
                                       "-c",
                                       "core.hooksPath=" + path_utf8(scratch / "disabled-hooks"),
                                       "-c",
                                       "core.quotePath=false",
                                       "-c",
                                       "protocol.allow=never"};
    const auto filters = configure_observation(git, scratch, root, repo.directory, context, arguments);
    const auto prefix = arguments.size();
    arguments.insert(arguments.end(), {"diff", "--cached", "--raw", "-z", "--no-ext-diff", "--no-textconv",
                                       "--ignore-submodules=none", "--no-renames"});
    const auto staged = checked_output(git, context, scratch / "staged.log", arguments);
    if (!staged.empty())
    {
        const auto entries = records(staged);
        return entries.size() % 2 == 0 && entries.front().starts_with(':') ? Cleanliness::Dirty
                                                                           : Cleanliness::Unknown;
    }

    arguments.resize(prefix);
    arguments.insert(arguments.end(), {"ls-files", "-v", "--stage", "-z"});
    const auto index = checked_output(git, context, scratch / "index.log", arguments);
    arguments.resize(prefix);
    verify_attributes(git, scratch, context, arguments, filters, records(index));

    arguments.resize(prefix);
    arguments.insert(arguments.end(), {"status", "--porcelain=v1", "-z", "--untracked-files=all",
                                       "--ignore-submodules=all", "--no-renames"});
    const auto changes = checked_output(git, context, scratch / "status.log", arguments);
    const auto entries = records(changes);
    if (!entries.empty())
    {
        if (std::ranges::any_of(entries, [](auto entry) { return entry.size() < 4 || entry[2] != ' '; }))
        {
            return Cleanliness::Unknown;
        }

        return Cleanliness::Dirty;
    }

    return index_and_submodules(query, index);
}
} // namespace

GitWorkspace inspect_git_workspace(const fs::path &root, const fs::path &executable)
{
    GitWorkspace result;
    try
    {
        result.revision = git_head_revision(root);
        if (result.revision && executable.is_absolute() && platform::executable_file(executable))
        {
            const auto git = fs::canonical(executable);
            const auto workspace = fs::canonical(root);
            const auto relative = git.lexically_relative(workspace);
            if (relative.empty() || *relative.begin() == "..")
            {
                const auto repo = git_detail::repository(root);
                const auto index = repo.directory / "index";
                const auto stamp = [&] {
                    return std::pair(fs::file_size(index), fs::last_write_time(index));
                };
                const auto before = stamp();
                const auto observed = status({git, workspace, repo, *result.revision, 0});
                if (stamp() == before && git_head_revision(root) == result.revision)
                {
                    result.cleanliness = observed;
                }
            }
        }
    }
    catch (const std::runtime_error &)
    {
        // Revision and cleanliness are independent observations.
    }

    return result;
}
} // namespace dh::source_control
