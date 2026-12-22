#include "planning_context.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

namespace dh
{
std::string_view capability_name(Capability capability)
{
    switch (capability)
    {
    case Capability::EditorBuild:
        return "editor_build";
    case Capability::AssetValidation:
        return "asset_validation";
    case Capability::AutomationTests:
        return "automation_tests";
    case Capability::Compilation:
        return "compilation";
    case Capability::Packaging:
        return "packaging";
    case Capability::PackageSceneSelection:
        return "package_scene_selection";
    case Capability::PackageBootScene:
        return "package_boot_scene";
    case Capability::StrictPackage:
        return "strict_package";
    case Capability::PackageIoStore:
        return "package_iostore";
    case Capability::PackageContentPolicy:
        return "package_content_policy";
    }

    throw std::logic_error("Unknown capability");
}

const EngineAdapter &resolve_adapter(std::span<const EngineAdapter> adapters, std::string_view provider,
                                     SourceLocation source)
{
    const auto adapter = std::ranges::find(adapters, provider, &EngineAdapter::provider);
    if (adapter == adapters.end())
    {
        throw std::invalid_argument(
            at_source(source, "Engine adapter unavailable: " + std::string(provider)));
    }

    return *adapter;
}

namespace workflow_detail
{
Capability operation_capability(Operation operation)
{
    switch (operation)
    {
    case Operation::BuildEditor:
    case Operation::EditorBundle:
        return Capability::EditorBuild;
    case Operation::Validate:
        return Capability::AssetValidation;
    case Operation::Test:
        return Capability::AutomationTests;
    case Operation::Package:
        return Capability::Packaging;
    case Operation::Build:
        return Capability::Compilation;
    case Operation::Publish:
    case Operation::Setup:
    case Operation::UgsUpdate:
    case Operation::ConsumeSecret:
        break;
    }

    throw std::logic_error("Unknown operation");
}

std::vector<CapabilityRequirement> step_capabilities(const Step &step)
{
    if (step.operation == Operation::Setup || step.operation == Operation::Publish ||
        step.operation == Operation::ConsumeSecret || step.operation == Operation::UgsUpdate)
    {
        return {};
    }

    std::vector<CapabilityRequirement> result{{operation_capability(step.operation)}};
    if (step.package.scenes)
    {
        result.push_back({Capability::PackageSceneSelection, step.package.scenes->source});
    }

    if (step.package.boot)
    {
        result.push_back({Capability::PackageBootScene, step.package.boot->source});
    }

    if (step.package.strict && step.package.strict->value)
    {
        result.push_back({Capability::StrictPackage, step.package.strict->source});
    }

    if (step.package.container && step.package.container->value != PackageContainer::Pak)
    {
        result.push_back({Capability::PackageIoStore, step.package.container->source});
    }

    return result;
}

void require_step_capabilities(const Step &step, const EngineAdapter &adapter, ResolvedStep &resolved)
{
    auto requirements = step_capabilities(step);
    const auto &policy = resolved.package.content_policy;
    if (policy && !resolved.package.scenes.empty())
    {
        requirements.push_back({Capability::PackageContentPolicy, policy->source});
    }

    std::string missing;
    for (const auto &[capability, source] : requirements)
    {
        resolved.required_capabilities.push_back(capability);
        if (std::ranges::find(adapter.capabilities, capability) != adapter.capabilities.end())
        {
            continue;
        }

        if (!missing.empty())
        {
            missing += '\n';
        }

        missing += at_source(source, "Engine provider " + std::string(adapter.provider) + " cannot perform " +
                                         std::string(operation_name(step.operation)) +
                                         ": missing capability " + std::string(capability_name(capability)));
    }

    if (!missing.empty())
    {
        throw std::invalid_argument(missing);
    }
}
} // namespace workflow_detail

} // namespace dh
