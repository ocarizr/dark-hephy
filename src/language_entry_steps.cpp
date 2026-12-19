#include "language_entry_projection.hpp"
#include <stdexcept>

namespace dh::syntax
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

void EntryProjection::pipeline(const EntryEvent &event)
{
    if (event.stage != Stage::Open && event.stage != Stage::Value)
    {
        return;
    }

    const auto &node = *event.node;
    const auto &name = *event.root->name;
    if (node.kind == Kind::Pipeline)
    {
        if (reserved_workflow(name.value) || !result.pipelines.try_emplace(name.value).second)
        {
            error(event, "duplicate or reserved workflow name",
                  event.edition == DefinitionEdition::Format2 ? name.source : event.cursor);
        }

        return;
    }

    auto &pipeline = result.pipelines.at(name.value);
    if (node.kind == Kind::Variable)
    {
        binding(event, pipeline.variables);
    }
    else if (node.kind == Kind::Step)
    {
        auto &step =
            pipeline.steps.emplace_back(*node.operation, PackageOptions{}, std::nullopt, node.source);
        if (step.operation == Operation::EditorBundle)
        {
            step.editor_bundle = EditorBundleOptions{EditorBundleFormat::Ugs};
        }
    }
    else if (node.kind == Kind::Parent)
    {
        pipeline.environment = reference<environment::RecipeId>(*node.value);
    }
    else
    {
        step_value(event, pipeline.steps.back());
    }
}

void EntryProjection::step_value(const EntryEvent &event, Step &step)
{
    const auto &node = *event.node;
    switch (step.operation)
    {
    case Operation::Build:
    case Operation::Package:
        build_option(event, step);
        break;
    case Operation::Publish:
        if (node.kind == Kind::To)
        {
            step.publish_to = string(*node.value);
        }
        else
        {
            step.publish_archive = archive(event);
        }

        break;
    case Operation::EditorBundle:
        bundle_option(event, *step.editor_bundle);
        break;
    case Operation::UgsUpdate: {
        const auto channel = spelling(*node.value);
        if (channel != "live" && channel != "preview")
        {
            error(event, "UGS update channel must be live or preview", node.value->source);
        }

        step.ugs_update = channel == "live" ? artifacts::UgsChannel::Live : artifacts::UgsChannel::Preview;
        break;
    }
    case Operation::ConsumeSecret: {
        auto reference = string(*node.value);
        if (reference.value == environment::engine_default_recipe)
        {
            error(event, "expected an unqualified secret alias", reference.source);
        }

        step.secret_input = std::move(reference);
        break;
    }
    default:
        throw std::logic_error("Expected an operation with options");
    }
}

void EntryProjection::bundle_option(const EntryEvent &event, EditorBundleOptions &bundle)
{
    const auto &node = *event.node;
    const auto &value = *node.value;
    if (node.kind == Kind::Format)
    {
        if (spelling(value) != "ugs")
        {
            error(event, "editor_bundle format must be ugs", value.source);
        }

        return;
    }

    if (deferred(value) || spelling(value).find('$') != std::string::npos)
    {
        error(event, "editor_bundle name must be a stable literal", value.source);
    }

    bundle.name = string(value);
}

void EntryProjection::build_option(const EntryEvent &event, Step &step)
{
    const auto &node = *event.node;
    switch (node.kind)
    {
    case Kind::Role:
        step.build.role = option<build::BuildRole>(event, ValueType::Role);
        break;
    case Kind::Configuration:
        step.build.configuration = option<build::BuildConfiguration>(event, ValueType::Configuration);
        break;
    case Kind::Platform:
        step.build.platform = option<build::TargetPlatform>(event, ValueType::Platform);
        break;
    case Kind::Target: {
        const auto &value = *node.value;
        if (!deferred(value) && !build::valid_target_name(spelling(value)))
        {
            error(event, "invalid build target name: expected an ASCII identifier", value.source);
        }

        step.build.target = string(value);
        break;
    }
    default:
        package_option(event, step.package);
        break;
    }
}

void EntryProjection::package_option(const EntryEvent &event, PackageOptions &package)
{
    const auto &node = *event.node;
    switch (node.kind)
    {
    case Kind::Scenes: {
        std::vector<SceneReference> scenes;
        scenes.reserve(node.children.size());
        for (const auto &scene : node.children)
        {
            scenes.push_back(reference<SceneId>(*scene.value));
        }

        package.scenes = Located<std::vector<SceneReference>>{std::move(scenes), node.extent};
        break;
    }
    case Kind::Boot:
        package.boot = reference<SceneId>(*node.value);
        break;
    case Kind::Archive:
        package.archive = archive(event);
        break;
    case Kind::Name: {
        auto name = string(*node.value);
        package.name = Located<PackageName>{{std::move(name.value)}, name.source};
        break;
    }
    case Kind::Container: {
        const auto literal = spelling(*node.value);
        const auto mode =
            std::ranges::find(containers, literal, [](const auto &entry) { return entry.first; });
        if (mode == std::end(containers))
        {
            error(event, "unknown package container: " + literal, node.value->source);
        }

        package.container = Located<PackageContainer>{mode->second, node.value->source};
        break;
    }
    case Kind::Policy:
        package.content_policy = reference<content::PolicyId>(*node.value);
        break;
    case Kind::Strict: {
        const auto &value = *node.value;
        const bool strict = !deferred(value) && std::get<bool>(std::get<ScalarLiteral>(value.value));
        package.strict = Located<bool>{strict, value.source};
        break;
    }
    default:
        throw std::logic_error("Expected a package option");
    }
}

Located<PackageArchive> EntryProjection::archive(const EntryEvent &event)
{
    const auto &value = *event.node->value;
    const auto literal = spelling(value);
    if (literal != zip_archive_format)
    {
        error(event, "unknown package archive format: " + literal, value.source);
    }

    return {PackageArchive::Zip, value.source};
}
} // namespace dh::syntax
