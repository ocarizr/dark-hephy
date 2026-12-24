#include "render.hpp"
#include "render_names.hpp"
#include <algorithm>
#include <array>
#include <iomanip>
#include <models/json.hpp>
#include <ostream>

namespace dh::cli
{
namespace fs = std::filesystem;

void print_scene(std::ostream &out, const dh::ResolvedScene &scene)
{
    out << "{\"name\":" << std::quoted(scene.name) << ",\"asset_id\":" << std::quoted(scene.asset_id) << '}';
}

Result<void> print_content_policy(std::ostream &out, const ResolvedContentPolicy &selection, bool has_scenes,
                                  bool json)
{
    const auto &policy = selection.policy;
    auto editor_name = content::severity_name(policy.editor_content);
    if (auto *error = editor_name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &editor = *editor_name.value_if();
    auto restricted_name = content::severity_name(policy.restricted_content);
    if (auto *error = restricted_name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &restricted = *restricted_name.value_if();
    const std::string_view enforcement = has_scenes ? "qualified_package" : "requires_explicit_scenes";
    if (json)
    {
        out << "{\"name\":" << dh::json_string(selection.name)
            << ",\"editor_content\":" << std::quoted(editor)
            << ",\"restricted_content\":" << std::quoted(restricted)
            << ",\"enforcement\":" << std::quoted(enforcement);
        if (policy.unlisted_maps != content::Severity::Ignore)
        {
            auto unlisted_name = content::severity_name(policy.unlisted_maps);
            if (auto *error = unlisted_name.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            out << ',' << std::quoted(content::unlisted_maps_field) << ':'
                << std::quoted(*unlisted_name.value_if());
        }
    }
    else
    {
        out << "content_policy @" << selection.name << " (editor_content = " << editor
            << ", restricted_content = " << restricted;
        if (policy.unlisted_maps != content::Severity::Ignore)
        {
            auto unlisted_name = content::severity_name(policy.unlisted_maps);
            if (auto *error = unlisted_name.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            out << ", " << content::unlisted_maps_field << " = " << *unlisted_name.value_if();
        }
    }

    const auto print_paths = [&](std::string_view field, const std::vector<std::string> &paths) {
        if (json)
        {
            out << ',' << std::quoted(field) << ':';
        }
        else
        {
            out << ", " << field << " = ";
        }

        out << '[';
        std::string_view separator;
        for (const auto &path : paths)
        {
            out << separator << dh::json_string(path);
            separator = ",";
        }

        out << ']';
    };
    print_paths(content::restricted_paths_field, policy.restricted_paths);
    print_paths(content::allowed_paths_field, policy.allowed_paths);
    if (json)
    {
        out << '}';
    }
    else
    {
        out << "; enforcement " << enforcement << ')';
    }

    return output_status(out);
}

Result<void> print_package_options(std::ostream &out, const dh::ResolvedPackageOptions &options)
{
    std::string_view separator;
    out << ",\"package\":{";
    if (!options.scenes.empty())
    {
        out << "\"scenes\":[";
        for (const auto &scene : options.scenes)
        {
            out << separator;
            print_scene(out, scene);
            separator = ",";
        }

        out << ']';
    }

    if (options.boot)
    {
        out << separator << "\"boot\":";
        print_scene(out, *options.boot);
        separator = ",";
    }

    if (options.strict)
    {
        out << separator << "\"strict\":" << (*options.strict ? "true" : "false");
        separator = ",";
    }

    if (options.name)
    {
        out << separator << "\"name\":" << dh::json_string(*options.name);
        separator = ",";
    }

    if (options.content_policy)
    {
        out << separator << "\"content_policy\":";
        auto print_content_policy_result =
            print_content_policy(out, *options.content_policy, !options.scenes.empty(), true);
        if (auto *error = print_content_policy_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        separator = ",";
    }

    if (options.container)
    {
        std::string_view mode = "project_default";
        if (*options.container == dh::PackageContainer::Pak)
        {
            mode = "pak";
        }
        else if (*options.container == dh::PackageContainer::IoStore)
        {
            mode = "iostore";
        }

        out << separator << "\"container\":" << dh::json_string(mode);
        separator = ",";
    }

    if (options.archive)
    {
        if (!options.name)
        {
            return Result<void>::failure({ErrorCode::InvalidState, "Missing planned package archive name"});
        }

        auto filename = artifacts::zip_filename(*options.name);
        if (auto *error = filename.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto path = std::string(artifacts::zip_export_directory) + "/" + *filename.value_if();
        out << separator << "\"archive\":{\"format\":\"zip\",\"path\":" << dh::json_string(path) << '}';
    }

    out << '}';

    return output_status(out);
}

Result<void> print_check(std::ostream &out, const application::CheckReport &report)
{
    out << "Definition valid\n";
    for (const auto &item : report.content_policies)
    {
        out << item.workflow << " package step " << item.step << ": ";
        if (item.policy)
        {
            auto rendered = print_content_policy(out, *item.policy, item.has_scenes, false);
            if (auto *error = rendered.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
        else
        {
            out << "content_policy requires a runtime input";
        }

        out << '\n';
    }

    return output_status(out);
}

} // namespace dh::cli
