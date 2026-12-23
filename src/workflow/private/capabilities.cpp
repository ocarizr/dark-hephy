#include "planning_context.hpp"
#include <algorithm>
#include <set>
#include <utility>

namespace dh
{
Result<std::string_view> capability_name(Capability capability)
{
    switch (capability)
    {
    case Capability::EditorBuild:
        return Result<std::string_view>::success("editor_build");
    case Capability::AssetValidation:
        return Result<std::string_view>::success("asset_validation");
    case Capability::AutomationTests:
        return Result<std::string_view>::success("automation_tests");
    case Capability::Compilation:
        return Result<std::string_view>::success("compilation");
    case Capability::Packaging:
        return Result<std::string_view>::success("packaging");
    case Capability::PackageSceneSelection:
        return Result<std::string_view>::success("package_scene_selection");
    case Capability::PackageBootScene:
        return Result<std::string_view>::success("package_boot_scene");
    case Capability::StrictPackage:
        return Result<std::string_view>::success("strict_package");
    case Capability::PackageIoStore:
        return Result<std::string_view>::success("package_iostore");
    case Capability::PackageContentPolicy:
        return Result<std::string_view>::success("package_content_policy");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidState, "Unknown capability"});
}

Result<const EngineAdapter *> resolve_adapter(std::span<const EngineAdapter> adapters,
                                              std::string_view provider, SourceLocation source)
{
    const auto adapter = std::ranges::find(adapters, provider, &EngineAdapter::provider);
    if (adapter == adapters.end())
    {
        return Result<const EngineAdapter *>::failure(
            {ErrorCode::InvalidInput,
             at_source(source, "Engine adapter unavailable: " + std::string(provider))});
    }

    return Result<const EngineAdapter *>::success(&*adapter);
}

namespace workflow_detail
{
Result<Capability> operation_capability(Operation operation)
{
    switch (operation)
    {
    case Operation::BuildEditor:
    case Operation::EditorBundle:
        return Result<Capability>::success(Capability::EditorBuild);
    case Operation::Validate:
        return Result<Capability>::success(Capability::AssetValidation);
    case Operation::Test:
        return Result<Capability>::success(Capability::AutomationTests);
    case Operation::Package:
        return Result<Capability>::success(Capability::Packaging);
    case Operation::Build:
        return Result<Capability>::success(Capability::Compilation);
    case Operation::Publish:
    case Operation::Setup:
    case Operation::UgsUpdate:
    case Operation::ConsumeSecret:
        break;
    }

    return Result<Capability>::failure({ErrorCode::InvalidState, "Unknown operation"});
}

Result<std::vector<CapabilityRequirement>> step_capabilities(const Step &step)
{
    if (step.operation == Operation::Setup || step.operation == Operation::Publish ||
        step.operation == Operation::ConsumeSecret || step.operation == Operation::UgsUpdate)
    {
        return Result<std::vector<CapabilityRequirement>>::success(std::vector<CapabilityRequirement>{});
    }

    auto operation_capability_result = operation_capability(step.operation);
    if (auto *error = operation_capability_result.error_if())
    {
        return Result<std::vector<CapabilityRequirement>>::failure(std::move(*error));
    }

    const auto operation = std::move(*operation_capability_result.value_if());
    std::vector<CapabilityRequirement> result{{operation}};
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

    return Result<std::vector<CapabilityRequirement>>::success(std::move(result));
}

Result<void> require_step_capabilities(const Step &step, const EngineAdapter &adapter, ResolvedStep &resolved)
{
    auto step_capabilities_result = step_capabilities(step);
    if (auto *error = step_capabilities_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto requirements = std::move(*step_capabilities_result.value_if());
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

        auto operation_name_result = operation_name(step.operation);
        if (auto *error = operation_name_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto capability_name_result = capability_name(capability);
        if (auto *error = capability_name_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        missing += at_source(source, "Engine provider " + std::string(adapter.provider) + " cannot perform " +
                                         std::string(std::move(*operation_name_result.value_if())) +
                                         ": missing capability " +
                                         std::string(std::move(*capability_name_result.value_if())));
    }

    if (!missing.empty())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, missing});
    }

    return Result<void>::success();
}
} // namespace workflow_detail

} // namespace dh
