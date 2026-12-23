#include "entry_projection.hpp"

namespace dh::language
{
namespace
{
using Kind = EntryKind;
using Stage = EntryStage;

bool reserved_workflow(std::string_view name)
{
    return (name != build_workflow &&
            std::ranges::find(builtin_workflows, name) != std::end(builtin_workflows)) ||
           name == reserved_lightbake_workflow;
}

constexpr std::pair<std::string_view, PackageContainer> containers[]{
    {"pak", PackageContainer::Pak},
    {"iostore", PackageContainer::IoStore},
    {"project_default", PackageContainer::ProjectDefault},
};
} // namespace

Result<void> EntryProjection::pipeline(const EntryEvent &event)
{
    if (event.stage != Stage::Open && event.stage != Stage::Value)
    {
        return Result<void>::success();
    }

    const auto &node = *event.node;
    const auto &name = *event.root->name;
    if (node.kind == Kind::Pipeline)
    {
        if (reserved_workflow(name.value) || !result.pipelines.try_emplace(name.value).second)
        {
            return Result<void>::failure(
                error(event, "duplicate or reserved workflow name",
                      event.edition == DefinitionEdition::Format2 ? name.source : event.cursor));
        }

        return Result<void>::success();
    }

    const auto found = result.pipelines.find(name.value);
    if (found == result.pipelines.end())
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Missing pipeline declaration"});
    }

    auto &pipeline = found->second;
    if (node.kind == Kind::Variable)
    {
        return binding(event, pipeline.variables);
    }

    if (node.kind == Kind::Step)
    {
        auto &step = pipeline.steps.emplace_back(Step{*node.operation, {}, {}, node.source});
        if (step.operation == Operation::EditorBundle)
        {
            step.editor_bundle = EditorBundleOptions{EditorBundleFormat::Ugs};
        }
    }
    else if (node.kind == Kind::Parent)
    {
        return assign_field(pipeline.environment, reference<environment::RecipeId>(*node.value));
    }
    else
    {
        if (pipeline.steps.empty())
        {
            return Result<void>::failure({ErrorCode::InvalidState, "Missing workflow step"});
        }

        return step_value(event, pipeline.steps.back());
    }

    return Result<void>::success();
}

Result<void> EntryProjection::step_value(const EntryEvent &event, Step &step)
{
    const auto &node = *event.node;
    switch (step.operation)
    {
    case Operation::Build:
    case Operation::Package:
        return build_option(event, step);
    case Operation::Publish:
        return node.kind == Kind::To ? assign_field(step.publish_to, string(*node.value))
                                     : assign_field(step.publish_archive, archive(event));
    case Operation::EditorBundle:
        return bundle_option(event, *step.editor_bundle);
    case Operation::UgsUpdate: {
        auto spelling_result = spelling(*node.value);
        if (auto *error = spelling_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto channel = std::move(*spelling_result.value_if());
        if (channel != "live" && channel != "preview")
        {
            return Result<void>::failure(
                error(event, "UGS update channel must be live or preview", node.value->source));
        }

        step.ugs_update = channel == "live" ? artifacts::UgsChannel::Live : artifacts::UgsChannel::Preview;
        break;
    }
    case Operation::ConsumeSecret: {
        auto string_result = string(*node.value);
        if (auto *error = string_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto reference = std::move(*string_result.value_if());
        if (reference.value == environment::engine_default_recipe)
        {
            return Result<void>::failure(
                error(event, "expected an unqualified secret alias", reference.source));
        }

        step.secret_input = std::move(reference);
        break;
    }
    default:
        return Result<void>::failure({ErrorCode::InvalidState, "Expected an operation with options"});
    }

    return Result<void>::success();
}

Result<void> EntryProjection::bundle_option(const EntryEvent &event, EditorBundleOptions &bundle)
{
    const auto &node = *event.node;
    const auto &value = *node.value;
    if (node.kind == Kind::Format)
    {
        auto spelling_2_result = spelling(value);
        if (auto *error = spelling_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (std::move(*spelling_2_result.value_if()) != "ugs")
        {
            return Result<void>::failure(error(event, "editor_bundle format must be ugs", value.source));
        }

        return Result<void>::success();
    }

    if (deferred(value))
    {
        return Result<void>::failure(
            error(event, "editor_bundle name must be a stable literal", value.source));
    }

    auto spelling_result = spelling(value);
    if (auto *error = spelling_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto name = std::move(*spelling_result.value_if());
    if (name.find('$') != std::string::npos)
    {
        return Result<void>::failure(
            error(event, "editor_bundle name must be a stable literal", value.source));
    }

    auto string_result = string(value);
    if (auto *error = string_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    bundle.name = std::move(*string_result.value_if());

    return Result<void>::success();
}

Result<void> EntryProjection::build_option(const EntryEvent &event, Step &step)
{
    const auto &node = *event.node;
    switch (node.kind)
    {
    case Kind::Role: {
        auto option_3_result = option<build::BuildRole>(event, ValueType::Role);
        if (auto *error = option_3_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        step.build.role = std::move(*option_3_result.value_if());
        break;
    }
    case Kind::Configuration: {
        auto option_2_result = option<build::BuildConfiguration>(event, ValueType::Configuration);
        if (auto *error = option_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        step.build.configuration = std::move(*option_2_result.value_if());
        break;
    }
    case Kind::Platform: {
        auto option_result = option<build::TargetPlatform>(event, ValueType::Platform);
        if (auto *error = option_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        step.build.platform = std::move(*option_result.value_if());
        break;
    }
    case Kind::Target: {
        const auto &value = *node.value;
        if (!deferred(value))
        {
            auto spelling_result = spelling(value);
            if (auto *error = spelling_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            const auto name = std::move(*spelling_result.value_if());
            if (!build::valid_target_name(name))
            {
                return Result<void>::failure(
                    error(event, "invalid build target name: expected an ASCII identifier", value.source));
            }
        }

        auto string_result = string(value);
        if (auto *error = string_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        step.build.target = std::move(*string_result.value_if());
        break;
    }
    default: {
        auto package_option_result = package_option(event, step.package);
        if (auto *error = package_option_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        break;
    }
    }

    return Result<void>::success();
}

Result<void> EntryProjection::package_option(const EntryEvent &event, PackageOptions &package)
{
    const auto &node = *event.node;
    switch (node.kind)
    {
    case Kind::Scenes:
        return package_scenes(node, package);
    case Kind::Boot:
        return assign_field(package.boot, reference<SceneId>(*node.value));
    case Kind::Archive:
        return assign_field(package.archive, archive(event));
    case Kind::Name: {
        auto name = string(*node.value);
        if (auto *error = name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto &text = *name.value_if();
        package.name = Located<PackageName>{{std::move(text.value)}, text.source};
        return Result<void>::success();
    }
    case Kind::Container:
        return package_container(event, package);
    case Kind::Policy:
        return assign_field(package.content_policy, reference<content::PolicyId>(*node.value));
    case Kind::Strict:
        return package_strict(node, package);
    default:
        return Result<void>::failure({ErrorCode::InvalidState, "Expected a package option"});
    }
}

Result<void> EntryProjection::package_scenes(const EntryNode &node, PackageOptions &package)
{
    std::vector<SceneReference> scenes;
    scenes.reserve(node.children.size());
    for (const auto &scene : node.children)
    {
        auto bound = reference<SceneId>(*scene.value);
        if (auto *error = bound.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        scenes.push_back(std::move(*bound.value_if()));
    }

    package.scenes = Located<std::vector<SceneReference>>{std::move(scenes), node.extent};
    return Result<void>::success();
}

Result<void> EntryProjection::package_container(const EntryEvent &event, PackageOptions &package)
{
    const auto &value = *event.node->value;
    auto spelling_result = spelling(value);
    if (auto *error = spelling_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &literal = *spelling_result.value_if();
    const auto mode = std::ranges::find(containers, literal, [](const auto &entry) { return entry.first; });
    if (mode == std::end(containers))
    {
        return Result<void>::failure(error(event, "unknown package container: " + literal, value.source));
    }

    package.container = Located<PackageContainer>{mode->second, value.source};
    return Result<void>::success();
}

Result<void> EntryProjection::package_strict(const EntryNode &node, PackageOptions &package)
{
    const auto &value = *node.value;
    auto strict = deferred(value) ? Result<bool>::success(false) : read_boolean(value);
    if (auto *error = strict.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    package.strict = Located<bool>{*strict.value_if(), value.source};
    return Result<void>::success();
}

Result<Located<PackageArchive>> EntryProjection::archive(const EntryEvent &event)
{
    const auto &value = *event.node->value;
    auto spelling_result = spelling(value);
    if (auto *error = spelling_result.error_if())
    {
        return Result<Located<PackageArchive>>::failure(std::move(*error));
    }

    const auto literal = std::move(*spelling_result.value_if());
    if (literal != zip_archive_format)
    {
        return Result<Located<PackageArchive>>::failure(
            error(event, "unknown package archive format: " + literal, value.source));
    }

    return Result<Located<PackageArchive>>::success(
        Located<PackageArchive>{PackageArchive::Zip, value.source});
}
} // namespace dh::language
