#include "production/workflow_runtime.hpp"
#include <algorithm>
#include <environment/dependency_inspection.hpp>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/files.hpp>
#include <result/throwing_boundary.hpp>
#include <unreal/environment.hpp>

namespace dh::production
{
namespace
{
constexpr auto engine_root_environment = "DARKHEPHY_ENGINE_ROOT";

// CPP-11 Unreal and CPP-12 composition still expose throwing readiness callbacks.
template <typename T, typename Work> dh::Result<T> inspect_unreal_dependency(Work work)
{
    try
    {
        return dh::Result<T>::success(work());
    }
    catch (const std::invalid_argument &error)
    {
        return dh::Result<T>::failure({ErrorCode::InvalidInput, error.what()});
    }
    catch (const std::logic_error &error)
    {
        return dh::Result<T>::failure({ErrorCode::InvalidState, error.what()});
    }
    catch (const std::runtime_error &error)
    {
        return dh::Result<T>::failure({ErrorCode::DependencyFailure, error.what()});
    }
}
} // namespace

fs::path engine_root(const WorkflowOptions &o)
{
    if (!o.engine.empty())
    {
        return o.engine;
    }

    if (const auto path = dh::legacy::value_or_throw(platform::environment_value(engine_root_environment)))
    {
        return dh::from_utf8(*path);
    }

    return {};
}

fs::path require_engine_root(const WorkflowOptions &o)
{
    const auto engine = engine_root(o);
    if (engine.empty())
    {
        throw std::runtime_error("Set " + std::string(engine_root_environment) + " or pass " +
                                 "--engine UE_ROOT");
    }

    return fs::absolute(engine);
}

fs::path unreal_project(const WorkflowOptions &o, const EngineResource &resource)
{
    return o.file.parent_path() / dh::from_utf8(resource.project);
}

const ResolvedEditorBundle *ugs_build(std::span<const ResolvedStep> steps, size_t ordinal)
{
    const auto matching = std::ranges::find_if(steps, [ordinal](const auto &step) {
        return step.editor_bundle && step.editor_bundle->build_step == ordinal;
    });
    return matching == steps.end() ? nullptr : &*matching->editor_bundle;
}

namespace
{
const std::string *source_tool_blocker(const UnrealEngineLifecycle &engine, Operation operation)
{
    const std::string *blocker = nullptr;
    if (operation == Operation::Package)
    {
        blocker = &engine.package_blocker;
    }
    else if (operation == Operation::Build || operation == Operation::BuildEditor)
    {
        blocker = &engine.compile_blocker;
        if (operation == Operation::BuildEditor && blocker->empty() && engine.automation_tool.empty())
        {
            static const std::string automation = "Build AutomationTool and verify AutomationTool.dll";
            blocker = &automation;
        }
    }
    else if (operation == Operation::Validate || operation == Operation::Test)
    {
        blocker = &engine.launch_blocker;
    }

    return blocker;
}
} // namespace

std::vector<Operation> unreal_step_operations(std::span<const ResolvedStep> steps)
{
    std::vector<Operation> selected_operations;
    selected_operations.reserve(steps.size());
    std::ranges::transform(steps, std::back_inserter(selected_operations), &ResolvedStep::operation);
    return selected_operations;
}

std::string source_operation_blocker(const UnrealEngineLifecycle &engine, std::span<const ResolvedStep> steps)
{
    if (engine.distribution != UnrealBuildDistribution::SourceBuilt)
    {
        return {};
    }

    std::string result;
    for (const auto &step : steps)
    {
        if (ugs_build(steps, static_cast<size_t>(&step - steps.data()) + 1))
        {
            continue;
        }

        const auto operation = step.operation;
        const auto *blocker = source_tool_blocker(engine, operation);
        if (blocker && !blocker->empty())
        {
            if (!result.empty())
            {
                result += ". ";
            }

            result += std::string(dh::legacy::value_or_throw(operation_name(operation))) +
                      " requires source engine tools. " + *blocker;
        }
    }

    if (!result.empty() && supports_unreal_source_setup(current_host_target()))
    {
        result += ". A pipeline beginning with setup can prepare source tools";
    }

    return result;
}

InstalledUnreal locate_unreal(const WorkflowOptions &o, const dh::EngineResource &resource,
                              dh::HostTarget host, std::span<const dh::ResolvedStep> steps = {})
{
    auto project = unreal_project(o, resource);
    if (project.extension() != dh::unreal_project_extension || !fs::is_regular_file(project))
    {
        throw std::runtime_error("Missing Unreal project: " + project.string());
    }

    const auto root = require_engine_root(o);
    const auto engine = inspect_unreal_engine(root, host, o.providers.engine_source);
    if (engine.distribution == UnrealBuildDistribution::SourceBuilt)
    {
        const auto blocker = source_operation_blocker(engine, steps);
        if (!blocker.empty())
        {
            throw std::runtime_error(blocker);
        }

        const auto dotnet = engine.dotnet_hosts.size() == 1 ? engine.dotnet_hosts.front() : fs::path{};
        return {std::move(project), {engine.editor_command, dotnet, engine.automation_tool, root}};
    }

    const bool program_only = !steps.empty() && std::ranges::all_of(steps, [](const auto &step) {
        return step.required_capabilities.empty() ||
               (step.operation == dh::Operation::Build && step.build &&
                step.build->specification.role == dh::build::BuildRole::Program);
    });
    return {std::move(project), program_only ? dh::locate_program_tools(root, host) : dh::locate(root, host)};
}

namespace
{
UnrealEnvironmentResolution resolve_selected_recipe(const fs::path &root, const WorkflowEnvironment &selected,
                                                    std::span<const environment::Recipe> catalog,
                                                    const UnrealEngineLifecycle *source_engine,
                                                    std::span<const EngineSetupAction> checkout_actions)
{
    const auto build_step =
        std::ranges::find_if(selected.steps, [](const auto &step) { return step.build.has_value(); });
    const auto platform =
        build_step == selected.steps.end()
            ? dh::legacy::value_or_throw(build::resolve(build::BuildOperation::Build, {}, selected.host))
                  .platform
            : build_step->build->specification.platform;
    const auto builds_checkout_editor = std::ranges::any_of(checkout_actions, [](const auto &action) {
        return action.name == unreal_requirements::unreal_editor;
    });
    const auto builds_shader_worker = std::ranges::any_of(checkout_actions, [](const auto &action) {
        return action.name == unreal_requirements::unreal_shader_compile_worker;
    });
    auto capabilities = selected.capabilities;
    if (builds_checkout_editor || builds_shader_worker)
    {
        capabilities.push_back(Capability::Compilation);
    }

    const auto builds_project_editor = std::ranges::any_of(selected.steps, [](const auto &step) {
        return step.build && step.build->specification.role == build::BuildRole::Editor;
    });
    return resolve_unreal_environment(
        root, {platform, capabilities, selected.recipe, builds_checkout_editor || builds_project_editor},
        catalog, source_engine);
}
} // namespace

EnvironmentInspection inspect_workflow_environment(const WorkflowOptions &o, const Definition &file,
                                                   const WorkflowEnvironment &selected, bool preview,
                                                   bool source_setup,
                                                   const UnrealEngineLifecycle *source_engine,
                                                   std::span<const EngineSetupAction> checkout_actions)
{
    auto dotnet_scope = UnrealDotnetScope::Host;
    fs::path engine;
    environment::ResolveEngineRecipe resolve_engine;
    if (!source_setup && !selected.capabilities.empty())
    {
        resolve_engine = [&](std::span<const environment::Recipe> catalog) {
            return inspect_unreal_dependency<environment::EngineRecipe>([&] {
                engine = require_engine_root(o);
                auto resolved =
                    resolve_selected_recipe(engine, selected, catalog, source_engine, checkout_actions);
                dotnet_scope = resolved.dotnet_scope;
                return environment::EngineRecipe{std::move(resolved.requirements),
                                                 resolved.distribution == UnrealDistribution::Source
                                                     ? std::optional(resolved.recipe_version)
                                                     : std::nullopt};
            });
        };
    }

    const bool isolated_ugs =
        std::ranges::any_of(selected.steps,
                            [](const auto &step) { return step.editor_bundle.has_value(); }) &&
        std::ranges::all_of(selected.steps, [&](const auto &step) {
            return step.required_capabilities.empty() || step.editor_bundle ||
                   ugs_build(selected.steps, static_cast<size_t>(&step - selected.steps.data()) + 1);
        });
    const auto source_probe_scope = o.managed_setup_only && provisioning::has_machine_install_authority()
                                        ? UnrealSourceProbeScope::MachineHandoff
                                        : UnrealSourceProbeScope::Worker;
    const auto observe_unreal = [&](const environment::RequirementId &id,
                                    const environment::VersionConstraint &versions)
        -> std::optional<environment::EngineRequirementObservation> {
        if (!source_engine)
        {
            return environment::EngineRequirementObservation{
                observe_unreal_requirement(engine, id, versions, dotnet_scope)};
        }

        const auto component = unreal_source_machine_component(id);
        if (isolated_ugs && !component)
        {
            // The UGS producer provisions checkout tools inside the isolated build copy.
            return std::nullopt;
        }

        return environment::EngineRequirementObservation{
            observe_unreal_source_requirement(*source_engine, id, versions, source_probe_scope),
            component ? DependencyScope::Machine : DependencyScope::Checkout, component};
    };
    const auto observe = [&](const environment::RequirementId &id,
                             const environment::VersionConstraint &versions) {
        return inspect_unreal_dependency<std::optional<environment::EngineRequirementObservation>>(
            [&] { return observe_unreal(id, versions); });
    };
    auto evidence = dh::legacy::value_or_throw(environment::inspect_readiness(
        application::workflow_environment_recipes(file), selected.recipe,
        dh::legacy::value_or_throw(worker_dependency_root()), preview, resolve_engine, observe));
    return {
        std::move(evidence.requirements), std::move(evidence.unresolved_recipe), {}, evidence.recipe_version};
}

EngineAdapter workflow_adapter(const WorkflowOptions &o, const Definition &file, HostTarget target)
{
    const auto pipeline = file.pipelines.find(o.name);
    if (file.engine.provider == unreal_provider && pipeline != file.pipelines.end() &&
        std::ranges::any_of(pipeline->second.steps,
                            [](const auto &step) { return step.package.scenes.has_value(); }))
    {
        const auto root = engine_root(o);
        if (!root.empty())
        {
            return o.providers.unreal({}).probe({fs::absolute(root), target, true}).adapter;
        }
    }

    return o.providers.unreal({}).describe();
}

void revalidate_capabilities(const ResolvedPlan &plan, const EngineAdapter &adapter)
{
    for (const auto &step : plan.steps())
    {
        for (const auto capability : step.required_capabilities)
        {
            if (std::ranges::find(adapter.capabilities, capability) == adapter.capabilities.end())
            {
                throw std::runtime_error(
                    "Engine capability is no longer available: " +
                    std::string(dh::legacy::value_or_throw(capability_name(capability))));
            }
        }
    }
}
} // namespace dh::production
