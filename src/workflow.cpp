#include "workflow.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace dh
{
namespace
{
std::vector<Operation> workflow_operations(const Definition &file, std::string_view name)
{
    if (name == preflight_workflow)
    {
        return {Operation::BuildEditor, Operation::Validate, Operation::Test};
    }

    for (const auto &operation : operations)
    {
        if (operation.allowed_in_pipeline && operation.spelling == name)
        {
            return {operation.operation};
        }
    }

    if (auto entry = file.pipelines.find(name); entry != file.pipelines.end())
    {
        return entry->second;
    }

    throw std::invalid_argument("Unknown workflow: " + std::string(name));
}

std::vector<Capability> required_capabilities(Operation operation)
{
    switch (operation)
    {
    case Operation::BuildEditor:
        return {Capability::EditorBuild};
    case Operation::Validate:
        return {Capability::AssetValidation};
    case Operation::Test:
        return {Capability::AutomationTests};
    case Operation::Package:
        return {Capability::DevelopmentPackage};
    }

    throw std::logic_error("Unknown operation");
}
} // namespace

std::string_view operation_name(Operation operation)
{
    const auto spec = std::ranges::find(operations, operation, &OperationSpec::operation);
    if (spec == std::end(operations))
    {
        throw std::logic_error("Unknown operation");
    }

    return spec->spelling;
}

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
    case Capability::DevelopmentPackage:
        return "development_package";
    }

    throw std::logic_error("Unknown capability");
}

std::string_view host_target_name(HostTarget target)
{
    switch (target)
    {
    case HostTarget::Windows:
        return "windows";
    case HostTarget::Linux:
        return "linux";
    case HostTarget::MacOS:
        return "macos";
    }

    throw std::logic_error("Unknown host target");
}

const EngineAdapter &resolve_adapter(std::span<const EngineAdapter> adapters, std::string_view provider)
{
    const auto adapter = std::ranges::find(adapters, provider, &EngineAdapter::provider);
    if (adapter == adapters.end())
    {
        throw std::invalid_argument("Engine adapter unavailable: " + std::string(provider));
    }

    return *adapter;
}

ResolvedPlan::ResolvedPlan(std::string_view workflow, const EngineResource &engine, HostTarget target)
    : workflow_name(workflow), engine_resource(engine), host_target(target)
{
}

const std::string &ResolvedPlan::workflow() const
{
    return workflow_name;
}

const EngineResource &ResolvedPlan::engine() const
{
    return engine_resource;
}

HostTarget ResolvedPlan::target() const
{
    return host_target;
}

const std::vector<ResolvedStep> &ResolvedPlan::steps() const
{
    return resolved_steps;
}

ResolvedPlan plan(const Definition &file, std::string_view name, std::span<const EngineAdapter> adapters,
                  HostTarget target)
{
    const auto &adapter = resolve_adapter(adapters, file.engine.provider);
    ResolvedPlan result(name, file.engine, target);
    for (const auto operation : workflow_operations(file, name))
    {
        auto requirements = required_capabilities(operation);
        for (const auto capability : requirements)
        {
            if (std::ranges::find(adapter.capabilities, capability) == adapter.capabilities.end())
            {
                throw std::invalid_argument("Engine provider " + std::string(adapter.provider) +
                                            " cannot perform " + std::string(operation_name(operation)) +
                                            ": missing capability " +
                                            std::string(capability_name(capability)));
            }
        }

        result.resolved_steps.push_back({operation, std::move(requirements)});
    }

    return result;
}

int execute_plan(const ResolvedPlan &plan, const std::function<int(const ResolvedStep &, size_t)> &perform)
{
    size_t index = 0;
    for (const auto &step : plan.steps())
    {
        if (const auto status = perform(step, ++index); status != 0)
        {
            return status;
        }
    }

    return 0;
}
} // namespace dh
