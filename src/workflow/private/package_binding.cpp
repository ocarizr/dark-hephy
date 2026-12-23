#include "planning_context.hpp"
#include <algorithm>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <utility>

namespace dh
{
namespace
{
template <typename Text> Result<std::optional<std::string>> context_label(Result<Text> label)
{
    if (auto *error = label.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    return Result<std::optional<std::string>>::success(std::string(std::move(*label.value_if())));
}

Result<std::optional<std::string>> read_project_stem(std::string_view project)
{
    try
    {
        return Result<std::optional<std::string>>::success(artifacts::project_stem(project));
    }
    catch (const std::filesystem::filesystem_error &error)
    {
        return Result<std::optional<std::string>>::failure({ErrorCode::InvalidState, error.what()});
    }
}

Result<std::string> read_default_name(const build::Identity &identity, std::string_view project)
{
    try
    {
        return Result<std::string>::success(artifacts::default_logical_name(
            artifacts::GamePackage{identity.role}, {.project = std::string(project), .build = identity}));
    }
    catch (const std::filesystem::filesystem_error &error)
    {
        return Result<std::string>::failure({ErrorCode::IoFailure, error.what()});
    }
}
} // namespace

namespace workflow_detail
{
Result<void> check_logical_name(std::string_view name)
{
    try
    {
        artifacts::validate_logical_name(name);
    }
    catch (const std::invalid_argument &error)
    {
        return Result<void>::failure({ErrorCode::InvalidInput, error.what()});
    }

    return Result<void>::success();
}
} // namespace workflow_detail

Result<std::optional<std::string>> build_context_value(BuildContextVariable key, std::string_view project,
                                                       const build::Identity &identity,
                                                       const PackageNamingEvidence &evidence)
{
    switch (key)
    {
    case BuildContextVariable::Project: {
        return read_project_stem(project);
    }
    case BuildContextVariable::Engine:
        return Result<std::optional<std::string>>::success(std::optional<std::string>{
            evidence.engine_display_name.empty() ? identity.engine
                                                 : std::string(evidence.engine_display_name)});
    case BuildContextVariable::EngineVersion:
        return Result<std::optional<std::string>>::success(
            std::optional<std::string>{evidence.engine_version});
    case BuildContextVariable::Target:
        return Result<std::optional<std::string>>::success(
            std::optional<std::string>{identity.target ? identity.target : evidence.target});
    case BuildContextVariable::Role:
        return context_label(build::role_label(identity.role));
    case BuildContextVariable::Platform:
        return context_label(build::native_platform_name(identity.platform));
    case BuildContextVariable::Configuration:
        return context_label(build::configuration_label(identity.configuration));
    case BuildContextVariable::Revision:
        return Result<std::optional<std::string>>::success(
            std::optional<std::string>{evidence.source_revision});
    case BuildContextVariable::Changelist:
        return Result<std::optional<std::string>>::success(std::optional<std::string>{
            evidence.source_changelist ? std::optional(std::to_string(*evidence.source_changelist))
                                       : std::nullopt});
    }

    return Result<std::optional<std::string>>::failure(
        {ErrorCode::InvalidState, "Unknown build-context variable"});
}

Result<std::optional<ResolvedContentPolicy>> resolve_content_policy(
    const Definition &file, const std::optional<ContentPolicyReference> &reference)
{
    if (!bound(reference))
    {
        return Result<std::optional<ResolvedContentPolicy>>::success(std::optional<ResolvedContentPolicy>{});
    }

    const auto &name = reference->value.name;
    const auto policy = file.content_policies.find(name);
    if (policy == file.content_policies.end())
    {
        return Result<std::optional<ResolvedContentPolicy>>::failure(workflow_detail::fail_reference(
            file, workflow_detail::content_policy_kind, name, reference->source, file.content_policies));
    }

    return Result<std::optional<ResolvedContentPolicy>>::success(std::optional<ResolvedContentPolicy>{
        ResolvedContentPolicy{name, policy->second.value, reference->source}});
}

Result<void> require_content_policy_execution_supported(const Definition &file, std::string_view workflow)
{
    const auto pipeline = file.pipelines.find(workflow);
    if (pipeline == file.pipelines.end())
    {
        return Result<void>::success();
    }

    for (const auto &step : pipeline->second.steps)
    {
        auto resolve_content_policy_result = resolve_content_policy(file, step.package.content_policy);
        if (auto *error = resolve_content_policy_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto policy = std::move(*resolve_content_policy_result.value_if());
        if (policy)
        {
            auto require_content_policy_scenes_result =
                require_content_policy_scenes(*policy, step.package.scenes.has_value());
            if (auto *error = require_content_policy_scenes_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }
    }

    return Result<void>::success();
}

namespace workflow_detail
{
Result<ResolvedScene> bind_scene(const Definition &file, const SceneReference &reference)
{
    const auto &engine = file.engine;
    const auto alias = engine.scenes.find(reference.value.name);
    if (alias == engine.scenes.end())
    {
        if (file.edition == DefinitionEdition::Format2)
        {
            return Result<ResolvedScene>::failure(
                fail_reference(file, scene_kind, reference.value.name, reference.source, engine.scenes));
        }

        std::string message = "unknown scene: " + reference.value.name + "; available scenes:";
        std::string_view separator = " ";
        for (const auto &scene : engine.scenes)
        {
            message += separator;
            message += scene.first;
            separator = ", ";
        }

        if (engine.scenes.empty())
        {
            message += " (none)";
        }

        return Result<ResolvedScene>::failure(
            {ErrorCode::InvalidInput, at_source(reference.source, message)});
    }

    return Result<ResolvedScene>::success(ResolvedScene{alias->first, alias->second.value, reference.source});
}

Result<void> validate_package_name(std::string_view name, SourceLocation source)
{
    auto checked = check_logical_name(name);
    if (auto *error = checked.error_if())
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, at_source(source, "package.name: " + error->message)});
    }

    return Result<void>::success();
}

template <typename Resolve>
Result<std::string> render_package_name(const PackageName &name, const Resolve &substitute)
{
    std::string result;
    size_t start = 0;
    for (const auto &part : name.interpolations)
    {
        if (part.literal_offset < start || part.literal_offset > name.literal.size())
        {
            return Result<std::string>::failure(
                {ErrorCode::InvalidState, "Invalid package name interpolation offset"});
        }

        result.append(name.literal, start, part.literal_offset - start);
        auto substitute_result = substitute(part);
        if (auto *error = substitute_result.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        result += std::move(*substitute_result.value_if());
        start = part.literal_offset;
    }

    result.append(name.literal, start, std::string::npos);
    return Result<std::string>::success(std::move(result));
}

Result<void> resolve_package_name(const Step &step, const EngineResource &engine, const ResolvedBuild &build,
                                  const PackageNamingRules &rules, PackageNamingEvidence evidence,
                                  ResolvedPackageOptions &package)
{
    auto identity_result = build.identity(engine.provider);
    if (auto *error = identity_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto identity = std::move(*identity_result.value_if());
    evidence.engine_display_name = rules.display_name;
    package.source_revision = evidence.source_revision;
    package.project_snapshot = std::move(evidence.project_snapshot);
    if (!step.package.name)
    {
        if (!build.specification.target && rules.use_project_name && rules.use_project_name(build))
        {
            identity.target.reset();
        }

        auto named = read_default_name(identity, engine.project);
        if (auto *error = named.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto &name = *named.value_if();
        auto validate_package_name_2_result = validate_package_name(name, step.source);
        if (auto *error = validate_package_name_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        package.name = std::move(name);
        return Result<void>::success();
    }

    const auto &field = *step.package.name;
    if (unbound(field.source))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, at_source(field.source, "package.name requires a runtime input")});
    }

    const auto expand = [&](const ContextInterpolation &part) -> Result<std::string> {
        auto observed = build_context_value(part.key, engine.project, identity, evidence);
        if (auto *error = observed.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        auto &value = *observed.value_if();
        if (value && !value->empty())
        {
            return Result<std::string>::success(std::move(*value));
        }

        const auto binding = std::ranges::find(build_context_bindings, part.key, &BuildContextBinding::key);
        if (binding == std::end(build_context_bindings))
        {
            return Result<std::string>::failure({ErrorCode::InvalidState, "Unknown build-context variable"});
        }

        const auto reason = !evidence.source_diagnostic.empty() ? " (" + evidence.source_diagnostic + ")"
                            : part.key == BuildContextVariable::Changelist
                                ? " (no project source changelist evidence)"
                                : "";
        return Result<std::string>::failure(
            {ErrorCode::InvalidInput,
             at_source(part.source, "build-context variable '" + std::string(binding->name) +
                                        "' is unavailable for package.name" + reason)});
    };
    auto render_package_name_result = render_package_name(field.value, expand);
    if (auto *error = render_package_name_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto name = std::move(*render_package_name_result.value_if());
    auto validate_package_name_result = validate_package_name(name, field.source);
    if (auto *error = validate_package_name_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    package.name = std::move(name);

    return Result<void>::success();
}

namespace
{
Result<void> bind_scenes(const Definition &file, const PackageOptions &options,
                         ResolvedPackageOptions &result)
{
    if (options.scenes)
    {
        if (options.scenes->value.empty())
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, at_source(options.scenes->source, "scene list must be nonempty")});
        }

        for (const auto &scene : options.scenes->value)
        {
            if (unbound(scene.source))
            {
                continue;
            }

            if (std::ranges::find(result.scenes, scene.value.name, &ResolvedScene::name) !=
                result.scenes.end())
            {
                return Result<void>::failure(
                    {ErrorCode::InvalidInput,
                     at_source(scene.source, "duplicate scene: " + scene.value.name)});
            }

            auto bind_scene_result = bind_scene(file, scene);
            if (auto *error = bind_scene_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            result.scenes.push_back(std::move(*bind_scene_result.value_if()));
        }
    }

    return Result<void>::success();
}

Result<void> bind_boot(const Definition &file, const PackageOptions &options, ResolvedPackageOptions &result)
{
    if (bound(options.boot))
    {
        auto bind_scene_result = bind_scene(file, *options.boot);
        if (auto *error = bind_scene_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        result.boot = std::move(*bind_scene_result.value_if());
        const bool unresolved_scene =
            options.scenes && std::ranges::any_of(options.scenes->value,
                                                  [](const auto &scene) { return unbound(scene.source); });
        if (!unresolved_scene &&
            std::ranges::find(result.scenes, result.boot->name, &ResolvedScene::name) == result.scenes.end())
        {
            std::string message = "boot scene is outside the selected set: " + result.boot->name;
            message += "; selected scenes:";
            std::string_view separator = " ";
            for (const auto &scene : result.scenes)
            {
                message += separator;
                message += scene.name;
                separator = ", ";
            }

            if (result.scenes.empty())
            {
                message += " (none)";
            }

            return Result<void>::failure({ErrorCode::InvalidInput, at_source(options.boot->source, message)});
        }
    }

    return Result<void>::success();
}

Result<void> validate_name_shape(const Located<PackageName> &name)
{
    const auto placeholder = [](const ContextInterpolation &) { return Result<std::string>::success("_"); };
    auto rendered = render_package_name(name.value, placeholder);
    if (auto *error = rendered.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return validate_package_name(*rendered.value_if(), name.source);
}
} // namespace

Result<ResolvedPackageOptions> bind_package(const Definition &file, const PackageOptions &options)
{
    ResolvedPackageOptions result;
    auto resolve_content_policy_result = resolve_content_policy(file, options.content_policy);
    if (auto *error = resolve_content_policy_result.error_if())
    {
        return Result<ResolvedPackageOptions>::failure(std::move(*error));
    }

    result.content_policy = std::move(*resolve_content_policy_result.value_if());
    if (options.container)
    {
        if (!options.scenes)
        {
            return Result<ResolvedPackageOptions>::failure(
                {ErrorCode::InvalidInput,
                 at_source(options.container->source, "container requires explicit scenes")});
        }

        result.container = options.container->value;
    }

    if (options.name)
    {
        auto checked = validate_name_shape(*options.name);
        if (auto *error = checked.error_if())
        {
            return Result<ResolvedPackageOptions>::failure(std::move(*error));
        }
    }

    auto bind_scenes_result = bind_scenes(file, options, result);
    if (auto *error = bind_scenes_result.error_if())
    {
        return Result<ResolvedPackageOptions>::failure(std::move(*error));
    }

    auto bind_boot_result = bind_boot(file, options, result);
    if (auto *error = bind_boot_result.error_if())
    {
        return Result<ResolvedPackageOptions>::failure(std::move(*error));
    }

    if (bound(options.strict))
    {
        result.strict = options.strict->value;
        if (*result.strict && !options.scenes)
        {
            return Result<ResolvedPackageOptions>::failure(
                {ErrorCode::InvalidInput,
                 at_source(options.strict->source, "strict = true requires explicit scenes")});
        }
    }

    if (options.archive)
    {
        if (!options.strict || (bound(options.strict) && !options.strict->value))
        {
            return Result<ResolvedPackageOptions>::failure(
                {ErrorCode::InvalidInput,
                 at_source(options.archive->source, "archive = zip requires strict = true")});
        }

        result.archive = options.archive->value;
    }

    return Result<ResolvedPackageOptions>::success(std::move(result));
}

} // namespace workflow_detail

} // namespace dh
