#include "workspace_inputs.hpp"
#include <algorithm>
#include <array>
#include <platform_contracts/files.hpp>
#include <platform_contracts/paths.hpp>
#include <random>

namespace dh::source_control::git_detail
{
namespace fs = std::filesystem;
using namespace std::chrono_literals;
using namespace std::string_view_literals;

static Result<std::string> scratch_name()
{
    std::random_device::result_type first{}, second{};
    try
    {
        std::random_device random;
        first = random();
        second = random();
    }
    catch (const std::runtime_error &)
    {
        return Result<std::string>::failure(
            {ErrorCode::Unavailable, "Cannot generate Git observation scratch name"});
    }

    return Result<std::string>::success("darkhephy-git-" + std::to_string(first) + "-" +
                                        std::to_string(second));
}

Result<fs::path> reserve_observation_directory(const fs::path &workspace)
{
    std::error_code status;
    const auto directory = fs::temp_directory_path(status);
    if (status)
    {
        return Result<fs::path>::failure(
            git_detail::metadata_error("Cannot locate Git observation scratch", status));
    }

    const auto temp = fs::canonical(directory, status);
    if (status)
    {
        return Result<fs::path>::failure(
            git_detail::metadata_error("Cannot resolve Git observation scratch", status));
    }

    const auto relative = temp.lexically_relative(workspace);
    if (!relative.empty() && (relative == "." || *relative.begin() != ".."))
    {
        return Result<fs::path>::failure(
            {ErrorCode::InvalidInput, "Git observation scratch is inside the workspace"});
    }

    auto name = scratch_name();
    if (auto *error = name.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto candidate = temp / *name.value_if();
    if (!fs::create_directory(candidate, status))
    {
        if (status)
        {
            return Result<fs::path>::failure(
                git_detail::metadata_error("Cannot reserve Git observation scratch", status));
        }

        return Result<fs::path>::failure(
            {ErrorCode::InvalidState, "Git observation scratch name is already occupied"});
    }

    return Result<fs::path>::success(std::move(candidate));
}

Result<std::string> checked_output(const fs::path &git, const platform::ProcessContext &context,
                                   const fs::path &log, std::span<const std::string> arguments)
{
    auto process = platform::run_process({git, arguments, context, log, git.parent_path(), 8s});
    if (auto *error = process.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    if (*process.value_if() != 0)
    {
        return Result<std::string>::failure(
            {ErrorCode::DependencyFailure,
             "Git observation exited with status " + std::to_string(*process.value_if())});
    }

    std::error_code status;
    const auto size = fs::file_size(log, status);
    if (status)
    {
        return Result<std::string>::failure(
            git_detail::metadata_error("Cannot inspect Git observation", status));
    }

    if (size > 32 * 1024 * 1024)
    {
        return Result<std::string>::failure({ErrorCode::IoFailure, "Git observation exceeds its read limit"});
    }

    return platform::read_file(log, "Cannot read Git observation");
}

Result<void> copy_scratch(const fs::path &from, const fs::path &to)
{
    std::error_code status;
    if (!fs::copy_file(from, to, status))
    {
        return Result<void>::failure(git_detail::metadata_error("Cannot copy Git observation input", status));
    }

    return Result<void>::success();
}

Result<void> copy_if_present(const fs::path &from, const fs::path &to)
{
    auto present = git_detail::entry_exists(from);
    if (auto *error = present.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return *present.value_if() ? copy_scratch(from, to) : Result<void>::success();
}

Result<void> write_scratch(const fs::path &path, std::string_view bytes)
{
    if (platform::create_exclusive_file(path, bytes) != platform::ExclusiveWrite::Complete)
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Cannot write Git observation scratch"});
    }

    return Result<void>::success();
}

Result<std::vector<std::string_view>> records(std::string_view output)
{
    std::vector<std::string_view> result;
    while (!output.empty())
    {
        const auto end = output.find('\0');
        if (end == output.npos || end == 0)
        {
            return Result<std::vector<std::string_view>>::failure(
                {ErrorCode::InvalidInput, "Malformed Git observation"});
        }

        result.push_back(output.substr(0, end));
        output.remove_prefix(end + 1);
    }

    return Result<std::vector<std::string_view>>::success(std::move(result));
}

static fs::path default_ignore_file(const platform::ProcessContext &context)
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

static Result<platform::ProcessContext> config_environment(const platform::ProcessContext &context)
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
        auto value = platform::environment_value(name);
        if (auto *error = value.error_if())
        {
            return Result<platform::ProcessContext>::failure(std::move(*error));
        }

        if (*value.value_if())
        {
            auto path = platform::path_from_utf8(**value.value_if());
            if (auto *error = path.error_if())
            {
                return Result<platform::ProcessContext>::failure(std::move(*error));
            }

            environment.emplace(name, std::move(*path.value_if()));
        }
    }

    return Result<platform::ProcessContext>::success(std::move(settings_context));
}

static Result<fs::path> configured_ignore_file(const fs::path &root, std::string_view row, size_t split)
{
    if (split == row.npos || row.substr(split + 1).starts_with('~'))
    {
        return Result<fs::path>::failure(
            {ErrorCode::InvalidInput, "Cannot resolve Git workspace exclude file"});
    }

    auto path = platform::path_from_utf8(row.substr(split + 1));
    if (auto *error = path.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    return Result<fs::path>::success(root / *path.value_if());
}

static Result<std::string> load_configuration(const fs::path &git, const fs::path &scratch,
                                              const fs::path &config,
                                              const platform::ProcessContext &settings)
{
    auto config_path = platform::path_to_utf8(config);
    if (auto *error = config_path.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    // Config enumeration does not run filters, hooks, or repository commands.
    const std::string query[]{"--git-dir=" + *config_path.value_if(), "config", "--no-includes", "--null",
                              "--list"};
    return checked_output(git, settings, scratch / "config.log", query);
}

static Result<void> configure_excludes(const fs::path &scratch, const fs::path &ignore,
                                       std::vector<std::string> &arguments)
{
    if (ignore.empty())
    {
        return Result<void>::success();
    }

    const auto excludes = scratch / "global-ignore";
    auto copied = copy_if_present(ignore, excludes);
    if (!copied)
    {
        return copied;
    }

    auto path = platform::path_to_utf8(excludes);
    if (auto *error = path.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    arguments.insert(arguments.end(), {"-c", "core.excludesFile=" + *path.value_if()});
    return Result<void>::success();
}

static Result<std::set<std::string>> inspect_options(const fs::path &root,
                                                     const std::vector<std::string_view> &rows,
                                                     fs::path &ignore, std::vector<std::string> &arguments)
{
    std::set<std::string> filters;
    for (const auto row : rows)
    {
        const auto split = row.find('\n');
        const auto key = row.substr(0, split);
        constexpr std::array settings{"core.filemode"sv, "core.ignorecase"sv, "core.symlinks"sv,
                                      "core.autocrlf"sv, "core.eol"sv,        "core.precomposeunicode"sv};
        if (std::ranges::find(settings, key) != settings.end())
        {
            if (split == row.npos)
            {
                return Result<std::set<std::string>>::failure(
                    {ErrorCode::InvalidInput, "Git workspace setting has no value"});
            }

            arguments.insert(arguments.end(),
                             {"-c", std::string(key) + '=' + std::string(row.substr(split + 1))});
        }
        else if (key == "core.excludesfile")
        {
            auto configured = configured_ignore_file(root, row, split);
            if (auto *error = configured.error_if())
            {
                return Result<std::set<std::string>>::failure(std::move(*error));
            }

            ignore = std::move(*configured.value_if());
        }
        else if (key.starts_with("filter.") && key.rfind('.') > 6)
        {
            filters.emplace(key.substr(7, key.rfind('.') - 7));
        }
        else if ((key.starts_with("extensions.") && key != "extensions.worktreeconfig") ||
                 key.starts_with("include") || key == "core.sparsecheckout" || key == "core.attributesfile" ||
                 (key == "core.repositoryformatversion" && row != "core.repositoryformatversion\n0"))
        {
            return Result<std::set<std::string>>::failure(
                {ErrorCode::Unavailable,
                 "Git workspace configuration requires unsupported observation inputs"});
        }
    }

    return Result<std::set<std::string>>::success(std::move(filters));
}

Result<std::set<std::string>> configure_observation(const fs::path &git, const fs::path &scratch,
                                                    const fs::path &root, const fs::path &config,
                                                    const platform::ProcessContext &context,
                                                    std::vector<std::string> &arguments)
{
    auto configured_environment = config_environment(context);
    if (auto *error = configured_environment.error_if())
    {
        return Result<std::set<std::string>>::failure(std::move(*error));
    }

    auto values = load_configuration(git, scratch, config, *configured_environment.value_if());
    if (auto *error = values.error_if())
    {
        return Result<std::set<std::string>>::failure(std::move(*error));
    }

    auto rows = records(*values.value_if());
    if (auto *error = rows.error_if())
    {
        return Result<std::set<std::string>>::failure(std::move(*error));
    }

    auto ignore = default_ignore_file(*configured_environment.value_if());
    auto filters = inspect_options(root, *rows.value_if(), ignore, arguments);
    if (!filters)
    {
        return filters;
    }

    auto excludes = configure_excludes(scratch, ignore, arguments);
    if (auto *error = excludes.error_if())
    {
        return Result<std::set<std::string>>::failure(std::move(*error));
    }

    return filters;
}

Result<void> verify_attributes(const fs::path &git, const fs::path &scratch,
                               const platform::ProcessContext &context, std::vector<std::string> arguments,
                               const std::set<std::string> &filters,
                               const std::vector<std::string_view> &index)
{
    if (filters.empty())
    {
        return Result<void>::success();
    }

    arguments.insert(arguments.end(), {"check-attr", "-z", "filter", "--"});
    const auto prefix = arguments.size();
    size_t batch = 0;
    size_t length = 0;
    const auto check = [&]() -> Result<void> {
        if (arguments.size() > prefix)
        {
            auto response = checked_output(
                git, context, scratch / ("attributes-" + std::to_string(batch++) + ".log"), arguments);
            if (auto *error = response.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            auto parsed = records(*response.value_if());
            if (auto *error = parsed.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            const auto &fields = *parsed.value_if();
            const auto count = arguments.size() - prefix;
            if (fields.size() != 3 * count)
            {
                return Result<void>::failure({ErrorCode::InvalidInput, "Incomplete Git attribute evidence"});
            }

            for (size_t row = 0; row < count; ++row)
            {
                if (fields[row * 3 + 1] != "filter" || filters.contains(std::string(fields[row * 3 + 2])))
                {
                    return Result<void>::failure(
                        {ErrorCode::Unavailable, "Git cleanliness requires an external filter"});
                }
            }

            arguments.resize(prefix);
            length = 0;
        }

        return Result<void>::success();
    };
    for (const auto row : index)
    {
        const auto tab = row.find('\t');
        if (tab == row.npos)
        {
            return Result<void>::failure({ErrorCode::InvalidInput, "Malformed Git index entry"});
        }

        const auto path = row.substr(tab + 1);
        if (length + path.size() > 8000)
        {
            auto checked = check();
            if (!checked)
            {
                return checked;
            }
        }

        length += path.size() + 3;
        arguments.emplace_back(path);
    }

    return check();
}
} // namespace dh::source_control::git_detail
