#include "production/workflow_runtime.hpp"
#include <algorithm>
#include <environment/dependency_inspection.hpp>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/files.hpp>
#include <platform_contracts/paths.hpp>
#include <unreal/environment.hpp>

namespace dh::production
{
namespace
{
constexpr auto engine_root_environment = "DARKHEPHY_ENGINE_ROOT";

} // namespace

Result<fs::path> engine_root(const WorkflowOptions &o)
{
    if (!o.engine.empty())
    {
        return Result<fs::path>::success(o.engine);
    }

    auto configured = platform::environment_value(engine_root_environment);
    if (auto *error = configured.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto &path = *configured.value_if();
    return path ? platform::path_from_utf8(*path) : Result<fs::path>::success();
}

Result<fs::path> require_engine_root(const WorkflowOptions &o)
{
    auto engine = engine_root(o);
    if (auto *error = engine.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    if (engine.value_if()->empty())
    {
        return Result<fs::path>::failure(
            {ErrorCode::Unavailable,
             "Set " + std::string(engine_root_environment) + " or pass --engine UE_ROOT"});
    }

    return resolve_workflow_path(*engine.value_if(), fs::absolute, "absolute");
}

Result<fs::path> unreal_project(const WorkflowOptions &o, const EngineResource &resource)
{
    auto project = platform::path_from_utf8(resource.project);
    if (auto *error = project.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    return Result<fs::path>::success(o.file.parent_path() / *project.value_if());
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

Result<std::string> source_operation_blocker(const UnrealEngineLifecycle &engine,
                                             std::span<const ResolvedStep> steps)
{
    if (engine.distribution != UnrealBuildDistribution::SourceBuilt)
    {
        return Result<std::string>::success();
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

            auto name = operation_name(operation);
            if (auto *error = name.error_if())
            {
                return Result<std::string>::failure(std::move(*error));
            }

            result += std::string(*name.value_if()) + " requires source engine tools. " + *blocker;
        }
    }

    if (!result.empty() && supports_unreal_source_setup(current_host_target()))
    {
        result += ". A pipeline beginning with setup can prepare source tools";
    }

    return Result<std::string>::success(std::move(result));
}

namespace
{
Result<InstalledUnreal> locate_unreal_tools(const WorkflowOptions &o, HostTarget host,
                                            std::span<const ResolvedStep> steps, fs::path project)
{
    auto engine_root = require_engine_root(o);
    if (auto *error = engine_root.error_if())
    {
        return Result<InstalledUnreal>::failure(std::move(*error));
    }

    const auto &root = *engine_root.value_if();
    const auto engine = inspect_unreal_engine(root, host, o.providers.engine_source);
    if (engine.distribution == UnrealBuildDistribution::SourceBuilt)
    {
        auto blocker = source_operation_blocker(engine, steps);
        if (auto *error = blocker.error_if())
        {
            return Result<InstalledUnreal>::failure(std::move(*error));
        }

        if (!blocker.value_if()->empty())
        {
            return Result<InstalledUnreal>::failure({ErrorCode::Unavailable, std::move(*blocker.value_if())});
        }

        const auto dotnet = engine.dotnet_hosts.size() == 1 ? engine.dotnet_hosts.front() : fs::path{};
        return Result<InstalledUnreal>::success(InstalledUnreal{
            std::move(project), {engine.editor_command, dotnet, engine.automation_tool, root}});
    }

    const bool program_only = !steps.empty() && std::ranges::all_of(steps, [](const auto &step) {
        return step.required_capabilities.empty() ||
               (step.operation == dh::Operation::Build && step.build &&
                step.build->specification.role == dh::build::BuildRole::Program);
    });
    auto tools = program_only ? dh::locate_program_tools(root, host) : dh::locate(root, host);
    if (auto *error = tools.error_if())
    {
        return Result<InstalledUnreal>::failure(std::move(*error));
    }

    return Result<InstalledUnreal>::success(
        InstalledUnreal{std::move(project), std::move(*tools.value_if())});
}
} // namespace

Result<InstalledUnreal> locate_unreal(const WorkflowOptions &o, const dh::EngineResource &resource,
                                      dh::HostTarget host, std::span<const dh::ResolvedStep> steps = {})
{
    auto project_path = unreal_project(o, resource);
    if (auto *error = project_path.error_if())
    {
        return Result<InstalledUnreal>::failure(std::move(*error));
    }

    auto &project = *project_path.value_if();
    if (project.extension() == dh::unreal_project_extension)
    {
        auto regular = filesystem_test(project, fs::is_regular_file);
        if (auto *error = regular.error_if())
        {
            return Result<InstalledUnreal>::failure(std::move(*error));
        }

        if (*regular.value_if())
        {
            return locate_unreal_tools(o, host, steps, std::move(project));
        }
    }

    auto display = platform::path_to_utf8(project);
    if (auto *error = display.error_if())
    {
        return Result<InstalledUnreal>::failure(std::move(*error));
    }

    return Result<InstalledUnreal>::failure(
        {ErrorCode::NotFound, "Missing Unreal project: " + *display.value_if()});
}

namespace
{
Result<UnrealEnvironmentResolution> resolve_selected_recipe(
    const fs::path &root, const WorkflowEnvironment &selected, std::span<const environment::Recipe> catalog,
    const UnrealEngineLifecycle *source_engine, std::span<const EngineSetupAction> checkout_actions)
{
    const auto build_step =
        std::ranges::find_if(selected.steps, [](const auto &step) { return step.build.has_value(); });
    auto specification = build_step == selected.steps.end()
                             ? build::resolve(build::BuildOperation::Build, {}, selected.host)
                             : Result<build::BuildSpecification>::success(build_step->build->specification);
    if (auto *error = specification.error_if())
    {
        return Result<UnrealEnvironmentResolution>::failure(std::move(*error));
    }

    const auto platform = specification.value_if()->platform;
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

Result<EnvironmentInspection> inspect_workflow_environment(
    const WorkflowOptions &o, const Definition &file, const WorkflowEnvironment &selected, bool preview,
    bool source_setup, const UnrealEngineLifecycle *source_engine,
    std::span<const EngineSetupAction> checkout_actions)
{
    auto dotnet_scope = UnrealDotnetScope::Host;
    fs::path engine;
    environment::ResolveEngineRecipe resolve_engine;
    if (!source_setup && !selected.capabilities.empty())
    {
        resolve_engine =
            [&](std::span<const environment::Recipe> catalog) -> Result<environment::EngineRecipe> {
            auto root = require_engine_root(o);
            if (auto *error = root.error_if())
            {
                return Result<environment::EngineRecipe>::failure(std::move(*error));
            }

            engine = std::move(*root.value_if());
            auto selected_recipe =
                resolve_selected_recipe(engine, selected, catalog, source_engine, checkout_actions);
            if (auto *error = selected_recipe.error_if())
            {
                return Result<environment::EngineRecipe>::failure(std::move(*error));
            }

            auto &resolved = *selected_recipe.value_if();
            dotnet_scope = resolved.dotnet_scope;
            return Result<environment::EngineRecipe>::success(environment::EngineRecipe{
                std::move(resolved.requirements), resolved.distribution == UnrealDistribution::Source
                                                      ? std::optional(resolved.recipe_version)
                                                      : std::nullopt});
        };
    }

    const bool isolated_ugs =
        std::ranges::any_of(selected.steps,
                            [](const auto &step) { return step.editor_bundle.has_value(); }) &&
        std::ranges::all_of(selected.steps, [&](const auto &step) {
            return step.required_capabilities.empty() || step.editor_bundle ||
                   ugs_build(selected.steps, static_cast<size_t>(&step - selected.steps.data()) + 1);
        });
    auto authority =
        o.managed_setup_only ? provisioning::has_machine_install_authority() : Result<bool>::success(false);
    if (auto *error = authority.error_if())
    {
        return Result<EnvironmentInspection>::failure(std::move(*error));
    }

    const auto source_probe_scope =
        *authority.value_if() ? UnrealSourceProbeScope::MachineHandoff : UnrealSourceProbeScope::Worker;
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
        return Result<std::optional<environment::EngineRequirementObservation>>::success(
            observe_unreal(id, versions));
    };
    auto worker = worker_dependency_root();
    if (auto *error = worker.error_if())
    {
        return Result<EnvironmentInspection>::failure(std::move(*error));
    }

    auto readiness =
        environment::inspect_readiness(application::workflow_environment_recipes(file), selected.recipe,
                                       *worker.value_if(), preview, resolve_engine, observe);
    if (auto *error = readiness.error_if())
    {
        return Result<EnvironmentInspection>::failure(std::move(*error));
    }

    auto &evidence = *readiness.value_if();
    return Result<EnvironmentInspection>::success(EnvironmentInspection{std::move(evidence.requirements),
                                                                        std::move(evidence.unresolved_recipe),
                                                                        {},
                                                                        evidence.recipe_version});
}

Result<EngineAdapter> workflow_adapter(const WorkflowOptions &o, const Definition &file, HostTarget target)
{
    const auto pipeline = file.pipelines.find(o.name);
    if (file.engine.provider == unreal_provider && pipeline != file.pipelines.end() &&
        std::ranges::any_of(pipeline->second.steps,
                            [](const auto &step) { return step.package.scenes.has_value(); }))
    {
        auto root = engine_root(o);
        if (auto *error = root.error_if())
        {
            return Result<EngineAdapter>::failure(std::move(*error));
        }

        if (!root.value_if()->empty())
        {
            auto absolute = resolve_workflow_path(*root.value_if(), fs::absolute, "absolute");
            if (auto *error = absolute.error_if())
            {
                return Result<EngineAdapter>::failure(std::move(*error));
            }

            return Result<EngineAdapter>::success(
                o.providers.unreal({}).probe({*absolute.value_if(), target, true}).adapter);
        }
    }

    return Result<EngineAdapter>::success(o.providers.unreal({}).describe());
}

Result<void> revalidate_capabilities(const ResolvedPlan &plan, const EngineAdapter &adapter)
{
    for (const auto &step : plan.steps())
    {
        for (const auto capability : step.required_capabilities)
        {
            if (std::ranges::find(adapter.capabilities, capability) == adapter.capabilities.end())
            {
                auto name = capability_name(capability);
                if (auto *error = name.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }

                return Result<void>::failure(
                    {ErrorCode::Unavailable,
                     "Engine capability is no longer available: " + std::string(*name.value_if())});
            }
        }
    }

    return Result<void>::success();
}
} // namespace dh::production
