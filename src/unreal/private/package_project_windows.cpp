#include "selected_package.hpp"
#include <fstream>
#include <iomanip>
#include <platform_contracts/files.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/windows_observation.hpp>
#include <sstream>

namespace fs = std::filesystem;

namespace dh
{
Result<void> validate_unreal_package_output(const fs::path &project, const fs::path &output)
{
    std::error_code status;
    auto ancestor = fs::weakly_canonical(output, status);
    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot resolve package output: " + status.message()});
    }

    while (ancestor != ancestor.root_path())
    {
        if (fs::is_directory(ancestor, status))
        {
            for (const auto *name : unreal_detail::project_inputs)
            {
                const auto input = project.parent_path() / name;
                if (fs::exists(input, status) && fs::equivalent(ancestor, input, status))
                {
                    auto input_name = platform::path_to_utf8(input);
                    return Result<void>::failure(
                        {ErrorCode::DependencyFailure,
                         input_name
                             ? "Package output is inside a project input directory: " + *input_name.value_if()
                             : "Package output is inside a project input directory"});
                }

                if (status)
                {
                    break;
                }
            }
        }

        if (status && status != std::errc::no_such_file_or_directory)
        {
            return Result<void>::failure(
                {ErrorCode::IoFailure, "Cannot inspect package output: " + status.message()});
        }

        ancestor = ancestor.parent_path();
    }

    return Result<void>::success();
}

} // namespace dh

namespace dh::unreal_detail
{
Result<void> require_plain_path(const fs::path &path)
{
    if (!platform::readable_windows_path_without_reparse_point(path))
    {
        auto name = platform::path_to_utf8(path);
        constexpr auto issue = "Unreadable or linked package input or evidence";
        return Result<void>::failure(
            {ErrorCode::IoFailure, name ? std::string(issue) + ": " + *name.value_if() : issue});
    }

    return Result<void>::success();
}

Result<void> create_fresh_directory(const fs::path &directory)
{
    std::error_code status;
    if (!fs::create_directory(directory, status))
    {
        auto name = platform::path_to_utf8(directory);
        auto message = status ? "Cannot create package directory: " + status.message()
                              : std::string("Package directory already exists");
        if (name)
        {
            message += ": " + *name.value_if();
        }

        return Result<void>::failure({ErrorCode::IoFailure, std::move(message)});
    }

    return Result<void>::success();
}

Result<std::string> read_evidence(const fs::path &path)
{
    auto name = platform::path_to_utf8(path);
    const auto diagnostic =
        name ? "Unreadable or empty evidence: " + *name.value_if() : "Unreadable or empty evidence";
    auto text = platform::read_file(path, diagnostic);
    if (!text || text.value_if()->empty())
    {
        return Result<std::string>::failure({ErrorCode::IoFailure, diagnostic});
    }

    if (text.value_if()->starts_with("\xef\xbb\xbf"))
    {
        text.value_if()->erase(0, 3);
    }

    return text;
}

Result<void> copy_package_tree(const fs::path &from, const fs::path &to)
{
    auto plain = require_plain_path(from);
    if (auto *error = plain.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::error_code status;
    const auto kind = fs::status(from, status);
    if (!status && fs::is_regular_file(kind) && fs::copy_file(from, to, status))
    {
        return Result<void>::success();
    }

    if (status || !fs::is_directory(kind))
    {
        auto name = platform::path_to_utf8(from);
        auto reason = name ? "Unsupported package input: " + *name.value_if() : "Unsupported package input";
        if (status)
        {
            reason += ": " + status.message();
        }

        return Result<void>::failure({ErrorCode::IoFailure, std::move(reason)});
    }

    auto created = create_fresh_directory(to);
    if (auto *error = created.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const fs::directory_iterator end;
    for (fs::directory_iterator entry(from, status); entry != end && !status; entry.increment(status))
    {
        auto copied = copy_package_tree(entry->path(), to / entry->path().filename());
        if (auto *error = copied.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot enumerate package input: " + status.message()});
    }

    return Result<void>::success();
}

namespace
{
Result<void> configure_boot(const fs::path &project, const std::string &boot)
{
    auto asset = dh::package_id(boot);
    if (auto *error = asset.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::error_code status;
    fs::create_directory(project.parent_path() / "Config", status);
    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot create package config path: " + status.message()});
    }

    const auto config = project.parent_path() / "Config/DefaultEngine.ini";
    if (fs::exists(config, status))
    {
        auto current = platform::read_file(config, "Cannot read package config");
        if (!current || current.value_if()->find('\0') != std::string::npos)
        {
            auto name = platform::path_to_utf8(config);
            return Result<void>::failure(
                {ErrorCode::InvalidInput, name ? "Unsupported encoding for " + *name.value_if()
                                               : "Unsupported package config encoding"});
        }
    }

    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot inspect package config: " + status.message()});
    }

    std::ofstream ini(config, std::ios::binary | std::ios::app);
    ini << "\r\n[/Script/EngineSettings.GameMapsSettings]\r\nGameDefaultMap=" << boot << "\r\n";
    ini.close();
    if (!ini)
    {
        auto name = platform::path_to_utf8(config);
        return Result<void>::failure(
            {ErrorCode::IoFailure, name ? "Could not set invocation-local boot map: " + *name.value_if()
                                        : "Could not set invocation-local boot map"});
    }

    return Result<void>::success();
}
} // namespace

Result<void> prepare_package_project(const fs::path &source, const fs::path &project,
                                     const dh::ResolvedPackageOptions &options)
{
    auto ready = create_fresh_directory(project.parent_path());
    if (auto *error = ready.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto descriptor = copy_package_tree(source, project);
    if (auto *error = descriptor.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    for (const auto *name : project_inputs)
    {
        const auto path = source.parent_path() / name;
        std::error_code status;
        if (fs::exists(fs::symlink_status(path, status)))
        {
            auto copied = copy_package_tree(path, project.parent_path() / name);
            if (auto *error = copied.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        if (status && status != std::errc::no_such_file_or_directory)
        {
            return Result<void>::failure(
                {ErrorCode::IoFailure, "Cannot inspect package input: " + status.message()});
        }
    }

    if (options.boot)
    {
        return configure_boot(project, options.boot->asset_id);
    }

    return Result<void>::success();
}

Result<dh::PackageGraph> read_source_graph(const fs::path &project)
{
    const auto reports = project.parent_path() / "Saved/Reports/AssetRegistryStatePages";
    std::ostringstream pages;
    for (unsigned page = 0;; ++page)
    {
        std::ostringstream name;
        name << "Page_" << std::setw(5) << std::setfill('0') << page << ".txt";
        const auto path = reports / name.str();
        std::error_code status;
        const auto present = fs::exists(path, status);
        if (status)
        {
            return Result<dh::PackageGraph>::failure(
                {ErrorCode::IoFailure, "Cannot inspect Asset Registry page: " + status.message()});
        }

        if (!present)
        {
            break;
        }

        auto content = read_evidence(path);
        if (auto *error = content.error_if())
        {
            return Result<dh::PackageGraph>::failure(std::move(*error));
        }

        pages << *content.value_if();
        if (!content.value_if()->ends_with('\n'))
        {
            pages << '\n';
        }
    }

    std::istringstream input(std::move(pages).str());
    return dh::source_package_graph(input);
}

Result<void> require_supported_dependencies(const dh::PackageGraph &graph,
                                            const dh::ExpectedPackages &expected)
{
    for (const auto &[id, evidence] : expected)
    {
        if (!evidence.required || !id.starts_with("/game/"))
        {
            continue;
        }

        for (const auto *directory : {"/game/__externalactors__/", "/game/__externalobjects__/"})
        {
            const std::string prefix = directory + id.substr(6) + "/";
            const auto candidate = graph.lower_bound(prefix);
            if (candidate != graph.end() && candidate->first.starts_with(prefix))
            {
                return Result<void>::failure(
                    {ErrorCode::DependencyFailure,
                     "External actor or object dependencies are unsupported for " + id});
            }
        }
    }

    return Result<void>::success();
}
} // namespace dh::unreal_detail
