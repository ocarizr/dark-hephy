#include "workflow_detail.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

namespace dh
{
std::optional<std::string> build_context_value(BuildContextVariable key, std::string_view project,
                                               const build::Identity &identity,
                                               const PackageNamingEvidence &evidence)
{
    switch (key)
    {
    case BuildContextVariable::Project:
        return artifacts::project_stem(project);
    case BuildContextVariable::Engine:
        return evidence.engine_display_name.empty() ? identity.engine
                                                    : std::string(evidence.engine_display_name);
    case BuildContextVariable::EngineVersion:
        return evidence.engine_version;
    case BuildContextVariable::Target:
        return identity.target ? identity.target : evidence.target;
    case BuildContextVariable::Role:
        return build::role_label(identity.role);
    case BuildContextVariable::Platform:
        return std::string(build::native_platform_name(identity.platform));
    case BuildContextVariable::Configuration:
        return std::string(build::configuration_label(identity.configuration));
    case BuildContextVariable::Revision:
        return evidence.source_revision;
    case BuildContextVariable::Changelist:
        return evidence.source_changelist ? std::optional(std::to_string(*evidence.source_changelist))
                                          : std::nullopt;
    }

    throw std::logic_error("Unknown build-context variable");
}

std::optional<ResolvedContentPolicy> resolve_content_policy(
    const Definition &file, const std::optional<ContentPolicyReference> &reference)
{
    if (!bound(reference))
    {
        return {};
    }

    const auto &name = reference->value.name;
    const auto policy = file.content_policies.find(name);
    if (policy == file.content_policies.end())
    {
        workflow_detail::fail_reference(file, workflow_detail::content_policy_kind, name, reference->source,
                                        file.content_policies);
    }

    return ResolvedContentPolicy{name, policy->second.value, reference->source};
}

void require_content_policy_scenes(const ResolvedContentPolicy &selection, bool has_scenes)
{
    if (!has_scenes)
    {
        throw std::invalid_argument(
            at_source(selection.source, "package uses content_policy @" + selection.name +
                                            "; content policy enforcement requires explicit scenes"));
    }
}

void require_content_policy_execution_supported(const Definition &file, std::string_view workflow)
{
    const auto pipeline = file.pipelines.find(workflow);
    if (pipeline == file.pipelines.end())
    {
        return;
    }

    for (const auto &step : pipeline->second.steps)
    {
        if (const auto policy = resolve_content_policy(file, step.package.content_policy))
        {
            require_content_policy_scenes(*policy, step.package.scenes.has_value());
        }
    }
}

namespace workflow_detail
{
ResolvedScene bind_scene(const Definition &file, const SceneReference &reference)
{
    const auto &engine = file.engine;
    const auto alias = engine.scenes.find(reference.value.name);
    if (alias == engine.scenes.end())
    {
        if (file.edition == DefinitionEdition::Format2)
        {
            fail_reference(file, scene_kind, reference.value.name, reference.source, engine.scenes);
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

        throw std::invalid_argument(at_source(reference.source, message));
    }

    return {alias->first, alias->second.value, reference.source};
}

void validate_package_name(std::string_view name, SourceLocation source)
{
    try
    {
        artifacts::validate_logical_name(name);
    }
    catch (const std::invalid_argument &error)
    {
        throw std::invalid_argument(at_source(source, "package.name: " + std::string(error.what())));
    }
}

template <typename Resolve> std::string render_package_name(const PackageName &name, const Resolve &resolve)
{
    std::string result;
    size_t start = 0;
    for (const auto &part : name.interpolations)
    {
        result.append(name.literal, start, part.literal_offset - start);
        result += resolve(part);
        start = part.literal_offset;
    }

    result.append(name.literal, start, std::string::npos);
    return result;
}

void resolve_package_name(const Step &step, const EngineResource &engine, const ResolvedBuild &build,
                          const PackageNamingRules &rules, PackageNamingEvidence evidence,
                          ResolvedPackageOptions &package)
{
    auto identity = build.identity(engine.provider);
    evidence.engine_display_name = rules.display_name;
    package.source_revision = evidence.source_revision;
    package.source_proof = evidence.source_proof;
    if (!step.package.name)
    {
        if (!build.specification.target && rules.use_project_name && rules.use_project_name(build))
        {
            identity.target.reset();
        }

        auto name = artifacts::default_logical_name(artifacts::GamePackage{identity.role},
                                                    {.project = engine.project, .build = identity});
        validate_package_name(name, step.source);
        package.name = std::move(name);
        return;
    }

    const auto &field = *step.package.name;
    if (unbound(field.source))
    {
        throw std::invalid_argument(at_source(field.source, "package.name requires a runtime input"));
    }

    auto name = render_package_name(field.value, [&](const ContextInterpolation &part) {
        if (auto value = build_context_value(part.key, engine.project, identity, evidence);
            value && !value->empty())
        {
            return std::move(*value);
        }

        const auto binding = std::ranges::find(build_context_bindings, part.key, &BuildContextBinding::key);
        const auto reason = !evidence.source_diagnostic.empty() ? " (" + evidence.source_diagnostic + ")"
                            : part.key == BuildContextVariable::Changelist
                                ? " (no project source changelist evidence)"
                                : "";
        throw std::invalid_argument(at_source(part.source, "build-context variable '" +
                                                               std::string(binding->name) +
                                                               "' is unavailable for package.name" + reason));
    });
    validate_package_name(name, field.source);
    package.name = std::move(name);
}

namespace
{
void bind_scenes(const Definition &file, const PackageOptions &options, ResolvedPackageOptions &result)
{
    if (options.scenes)
    {
        if (options.scenes->value.empty())
        {
            throw std::invalid_argument(at_source(options.scenes->source, "scene list must be nonempty"));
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
                throw std::invalid_argument(at_source(scene.source, "duplicate scene: " + scene.value.name));
            }

            result.scenes.push_back(bind_scene(file, scene));
        }
    }
}

void bind_boot(const Definition &file, const PackageOptions &options, ResolvedPackageOptions &result)
{
    if (bound(options.boot))
    {
        result.boot = bind_scene(file, *options.boot);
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

            throw std::invalid_argument(at_source(options.boot->source, message));
        }
    }
}
} // namespace

ResolvedPackageOptions bind_package(const Definition &file, const PackageOptions &options)
{
    ResolvedPackageOptions result;
    result.content_policy = resolve_content_policy(file, options.content_policy);
    if (options.container)
    {
        if (!options.scenes)
        {
            throw std::invalid_argument(
                at_source(options.container->source, "container requires explicit scenes"));
        }

        result.container = options.container->value;
    }

    if (options.name)
    {
        const auto &name = *options.name;
        const auto shape = render_package_name(name.value, [](const ContextInterpolation &) { return "_"; });
        validate_package_name(shape, name.source);
    }

    bind_scenes(file, options, result);
    bind_boot(file, options, result);

    if (bound(options.strict))
    {
        result.strict = options.strict->value;
        if (*result.strict && !options.scenes)
        {
            throw std::invalid_argument(
                at_source(options.strict->source, "strict = true requires explicit scenes"));
        }
    }

    if (options.archive)
    {
        if (!options.strict || (bound(options.strict) && !options.strict->value))
        {
            throw std::invalid_argument(
                at_source(options.archive->source, "archive = zip requires strict = true"));
        }

        result.archive = options.archive->value;
    }

    return result;
}

} // namespace workflow_detail

} // namespace dh
