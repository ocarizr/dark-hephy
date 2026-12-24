#include "production/workflow_observations.hpp"
#include <algorithm>
#include <unreal/environment.hpp>

namespace dh::production
{
using application::WorkflowUse;

namespace
{
Result<std::optional<EnvironmentInspection>> environment_observation(Result<EnvironmentInspection> inspected)
{
    if (auto *error = inspected.error_if())
    {
        return Result<std::optional<EnvironmentInspection>>::failure(std::move(*error));
    }

    return Result<std::optional<EnvironmentInspection>>::success(std::move(*inspected.value_if()));
}

struct UnrealWorkflowObservations
{
    const WorkflowOptions &o;
    const Definition &file;
    WorkflowUse use;
    HostTarget host;
    ObservedEngine &observed_engine;
    fs::path project;
    UnrealProjectSource project_source;

    decltype(file.pipelines)::const_iterator pipeline = file.pipelines.find(o.name);
    bool ugs_requested =
        pipeline != file.pipelines.end() && std::ranges::any_of(pipeline->second.steps, [](const auto &step) {
            return step.operation == Operation::EditorBundle;
        });
    bool source_setup_requested = supports_unreal_source_setup(host) && pipeline != file.pipelines.end() &&
                                  !pipeline->second.steps.empty() &&
                                  pipeline->second.steps.front().operation == Operation::Setup;
    std::string_view recipe = pipeline == file.pipelines.end() ? environment::engine_default_recipe
                                                               : pipeline->second.selected_environment();
    std::optional<source_control::EditorSource> editor_source{};
    QualifyBuildTarget discovery{};

    Result<void> ensure_lifecycle()
    {
        if (!observed_engine.lifecycle)
        {
            auto root = require_engine_root(o);
            if (auto *error = root.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            observed_engine.lifecycle =
                inspect_unreal_engine(*root.value_if(), host, o.providers.engine_source);
        }

        return Result<void>::success();
    }

    Result<const UnrealEngineLifecycle *> source_recipe_engine()
    {
        if (!supports_unreal_source_setup(host))
        {
            return Result<const UnrealEngineLifecycle *>::success(nullptr);
        }

        auto root = engine_root(o);
        if (auto *error = root.error_if())
        {
            return Result<const UnrealEngineLifecycle *>::failure(std::move(*error));
        }

        if (root.value_if()->empty() ||
            !environment::uses_engine_environment(application::workflow_environment_recipes(file), recipe))
        {
            return Result<const UnrealEngineLifecycle *>::success(nullptr);
        }

        auto observed = ensure_lifecycle();
        if (auto *error = observed.error_if())
        {
            return Result<const UnrealEngineLifecycle *>::failure(std::move(*error));
        }

        return Result<const UnrealEngineLifecycle *>::success(observed_engine.lifecycle->distribution ==
                                                                      UnrealBuildDistribution::SourceBuilt
                                                                  ? &*observed_engine.lifecycle
                                                                  : nullptr);
    }

    Result<const source_control::EditorSource *> verified_editor_source()
    {
        if (!editor_source)
        {
            auto root = require_engine_root(o);
            if (auto *error = root.error_if())
            {
                return Result<const source_control::EditorSource *>::failure(std::move(*error));
            }

            auto inspected = o.providers.editor_distribution.inspect(project, *root.value_if());
            if (auto *error = inspected.error_if())
            {
                return Result<const source_control::EditorSource *>::failure(std::move(*error));
            }

            editor_source = std::move(*inspected.value_if());
        }

        return Result<const source_control::EditorSource *>::success(&*editor_source);
    }

    Result<bool> permits_unbuilt_source()
    {
        if (source_setup_requested || ugs_requested)
        {
            return Result<bool>::success(true);
        }

        if (use == WorkflowUse::Run)
        {
            return Result<bool>::success(false);
        }

        auto source = source_recipe_engine();
        if (auto *error = source.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        return Result<bool>::success(*source.value_if() != nullptr);
    }

    Result<UnrealTargetDiscovery> targets(HostTarget target)
    {
        auto root = require_engine_root(o);
        if (auto *error = root.error_if())
        {
            return Result<UnrealTargetDiscovery>::failure(std::move(*error));
        }

        auto unbuilt = permits_unbuilt_source();
        if (auto *error = unbuilt.error_if())
        {
            return Result<UnrealTargetDiscovery>::failure(std::move(*error));
        }

        return Result<UnrealTargetDiscovery>::success(discover_unreal_targets(
            *root.value_if(), project, target, *unbuilt.value_if(), nullptr, o.providers.engine_source));
    }

    Result<std::string> qualify(const build::BuildSpecification &spec, const ResolvedPackageOptions &package)
    {
        if (!discovery)
        {
            auto root = require_engine_root(o);
            if (auto *error = root.error_if())
            {
                return Result<std::string>::failure(std::move(*error));
            }

            auto unbuilt = permits_unbuilt_source();
            if (auto *error = unbuilt.error_if())
            {
                return Result<std::string>::failure(std::move(*error));
            }

            std::optional<source_control::EngineImport> source;
            if (ugs_requested)
            {
                auto verified = verified_editor_source();
                if (auto *error = verified.error_if())
                {
                    return Result<std::string>::failure(std::move(*error));
                }

                source = (*verified.value_if())->engine;
            }

            discovery = unreal_build_target_resolver(*root.value_if(), project, host, *unbuilt.value_if(),
                                                     ugs_requested ? &observed_engine.lifecycle : nullptr,
                                                     source, o.providers.engine_source);
        }

        return discovery(spec, package);
    }

    Result<void> require_unambiguous_legacy_target(const WorkflowEnvironment &selected)
    {
        const auto legacy_package = std::ranges::find_if(selected.steps, [](const auto &step) {
            return step.operation == Operation::Package && step.build && !step.build->target;
        });
        if (legacy_package == selected.steps.end())
        {
            return Result<void>::success();
        }

        auto root = engine_root(o);
        if (auto *error = root.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (!root.value_if()->empty())
        {
            auto metadata = targets(selected.host);
            if (auto *error = metadata.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            const auto decision = metadata.value_if()->qualify(legacy_package->build->specification);
            if (decision.eligibility == UnrealTargetEligibility::Ambiguous)
            {
                return Result<void>::failure(
                    {ErrorCode::InvalidInput, "Unreal target ambiguous: " + decision.diagnostic});
            }
        }

        return Result<void>::success();
    }

    Result<EnvironmentInspection> inspect_source_setup(const WorkflowEnvironment &selected,
                                                       const UnrealEngineLifecycle *source)
    {
        auto preparation = inspect_unreal_source_setup(*observed_engine.lifecycle, host,
                                                       unreal_step_operations(selected.steps));
        auto inspected =
            inspect_workflow_environment(o, file, selected, true, !source, source, preparation.actions);
        if (auto *error = inspected.error_if())
        {
            return Result<EnvironmentInspection>::failure(std::move(*error));
        }

        auto &evidence = *inspected.value_if();
        if (source)
        {
            evidence.checkout_blocker = std::move(preparation.blocker);
        }
        else
        {
            evidence.unresolved_recipe = std::move(preparation.blocker);
        }

        evidence.engine_setup = std::move(preparation.actions);
        return inspected;
    }

    Result<std::optional<EnvironmentInspection>> inspect_engine_environment(
        const WorkflowEnvironment &selected, bool legacy)
    {
        auto recipe_engine = source_recipe_engine();
        if (auto *error = recipe_engine.error_if())
        {
            return Result<std::optional<EnvironmentInspection>>::failure(std::move(*error));
        }

        const auto *source = *recipe_engine.value_if();
        const bool legacy_source_run =
            use == WorkflowUse::Run && legacy && source && !matches_unreal_source_recipe(*source);
        if (source && !source_setup_requested && !legacy_source_run)
        {
            return environment_observation(
                inspect_workflow_environment(o, file, selected, true, false, source));
        }

        auto inspected = ensure_lifecycle();
        if (auto *error = inspected.error_if())
        {
            return Result<std::optional<EnvironmentInspection>>::failure(std::move(*error));
        }

        return inspect_checkout_environment(selected, source);
    }

    Result<std::optional<EnvironmentInspection>> inspect_checkout_environment(
        const WorkflowEnvironment &selected, const UnrealEngineLifecycle *source)
    {
        if (use != WorkflowUse::Run && !o.engine.empty() &&
            !observed_engine.lifecycle->metadata_blocker.empty())
        {
            return Result<std::optional<EnvironmentInspection>>::success(EnvironmentInspection{
                .requirements = {}, .unresolved_recipe = observed_engine.lifecycle->metadata_blocker});
        }

        if (source_setup_requested &&
            observed_engine.lifecycle->distribution == UnrealBuildDistribution::SourceBuilt)
        {
            return environment_observation(inspect_source_setup(selected, source));
        }

        auto blocker = source_operation_blocker(*observed_engine.lifecycle, selected.steps);
        if (auto *error = blocker.error_if())
        {
            return Result<std::optional<EnvironmentInspection>>::failure(std::move(*error));
        }

        if (!blocker.value_if()->empty())
        {
            return Result<std::optional<EnvironmentInspection>>::success(EnvironmentInspection{
                .requirements = {}, .unresolved_recipe = std::move(*blocker.value_if())});
        }

        return Result<std::optional<EnvironmentInspection>>::success();
    }

    Result<std::optional<EnvironmentInspection>> inspect(const WorkflowEnvironment &selected)
    {
        auto unambiguous = require_unambiguous_legacy_target(selected);
        if (auto *error = unambiguous.error_if())
        {
            return Result<std::optional<EnvironmentInspection>>::failure(std::move(*error));
        }

        const bool qualified_build = application::has_qualified_build(selected.steps);
        const bool legacy =
            !qualified_build && !selected.setup && selected.recipe == environment::engine_default_recipe;
        auto root = engine_root(o);
        if (auto *error = root.error_if())
        {
            return Result<std::optional<EnvironmentInspection>>::failure(std::move(*error));
        }

        if (!root.value_if()->empty() && !selected.capabilities.empty())
        {
            auto evidence = inspect_engine_environment(selected, legacy);
            if (!evidence || *evidence.value_if())
            {
                return evidence;
            }
        }

        return inspect_worker_environment(selected, qualified_build, legacy, root.value_if()->empty());
    }

    Result<std::optional<EnvironmentInspection>> inspect_worker_environment(
        const WorkflowEnvironment &selected, bool qualified_build, bool legacy, bool engine_unspecified)
    {
        if (use == WorkflowUse::Doctor)
        {
            const bool detailed = o.detailed_environment || qualified_build ||
                                  (observed_engine.lifecycle && observed_engine.lifecycle->distribution ==
                                                                    UnrealBuildDistribution::SourceBuilt);
            return environment_observation(inspect_workflow_environment(o, file, selected, detailed));
        }

        if (legacy && (use == WorkflowUse::Run || engine_unspecified))
        {
            return Result<std::optional<EnvironmentInspection>>::success();
        }

        auto evidence = inspect_workflow_environment(o, file, selected, true);
        if (auto *error = evidence.error_if())
        {
            return Result<std::optional<EnvironmentInspection>>::failure(std::move(*error));
        }

        if (legacy && !evidence.value_if()->unresolved_recipe.empty())
        {
            return Result<std::optional<EnvironmentInspection>>::success();
        }

        return Result<std::optional<EnvironmentInspection>>::success(std::move(*evidence.value_if()));
    }

    Result<PackageNamingEvidence> package_naming(const ResolvedBuild &build,
                                                 std::span<const ContextInterpolation> parts)
    {
        const auto needs = [&](BuildContextVariable key) {
            return std::ranges::find(parts, key, &ContextInterpolation::key) != parts.end();
        };
        auto evidence = package_source_naming(project_source, needs(BuildContextVariable::Revision));
        const bool needs_engine = needs(BuildContextVariable::EngineVersion);
        const bool needs_target = needs(BuildContextVariable::Target) && !build.target;
        if (!needs_engine && !needs_target)
        {
            return Result<PackageNamingEvidence>::success(std::move(evidence));
        }

        auto root = engine_root(o);
        if (auto *error = root.error_if())
        {
            return Result<PackageNamingEvidence>::failure(std::move(*error));
        }

        if (root.value_if()->empty())
        {
            return Result<PackageNamingEvidence>::success(std::move(evidence));
        }

        if (needs_engine)
        {
            auto observed = ensure_lifecycle();
            if (auto *error = observed.error_if())
            {
                return Result<PackageNamingEvidence>::failure(std::move(*error));
            }

            if (observed_engine.lifecycle->version)
            {
                evidence.engine_version = environment::version_text(*observed_engine.lifecycle->version);
            }
        }

        if (needs_target)
        {
            auto metadata = targets(host);
            if (auto *error = metadata.error_if())
            {
                return Result<PackageNamingEvidence>::failure(std::move(*error));
            }

            const auto selected = metadata.value_if()->qualify(build.specification);
            if (selected.target)
            {
                evidence.target = selected.target->name;
            }
        }

        return Result<PackageNamingEvidence>::success(std::move(evidence));
    }
};

Result<provisioning::MachineInstallPreview> preview_machine(OperatorProfile &profile,
                                                            provisioning::MachineComponent component,
                                                            const environment::VersionConstraint &required)
{
    auto loaded = profile.get();
    if (auto *error = loaded.error_if())
    {
        return Result<provisioning::MachineInstallPreview>::failure(std::move(*error));
    }

    const auto *settings = *loaded.value_if();
    const provisioning::MachineInstallPolicy no_policy;
    return Result<provisioning::MachineInstallPreview>::success(provisioning::preview_machine_install(
        component, required, settings ? settings->machine_install : no_policy));
}

PlanningOptions workflow_options(const std::shared_ptr<UnrealWorkflowObservations> &observed,
                                 OperatorProfile &profile)
{
    PlanningOptions options{
        .inspect = [observed](const auto &selected) { return observed->inspect(selected); },
        .qualify_build = [observed](const auto &spec,
                                    const auto &package) { return observed->qualify(spec, package); },
        .find_machine_installation =
            [&profile](auto component, const auto &required) {
                return preview_machine(profile, component, required);
            },
        .inspect_package_naming = [observed](const auto &build,
                                             auto parts) { return observed->package_naming(build, parts); },
        .inspect_editor_source =
            [observed] {
                auto source = observed->verified_editor_source();
                if (auto *error = source.error_if())
                {
                    return Result<EditorSourceStamp>::failure(std::move(*error));
                }

                return Result<EditorSourceStamp>::success(editor_source_stamp(**source.value_if()));
            }};
    if (observed->use != WorkflowUse::Doctor)
    {
        options.find_preparation = preparation_preview(profile);
    }

    return options;
}
} // namespace

Result<application::WorkflowPlanning> observe_unreal_workflow(const WorkflowOptions &o,
                                                              const Definition &file, WorkflowUse use,
                                                              ObservedEngine &engine,
                                                              OperatorProfile &operator_profile)
{
    const auto host = current_host_target();
    auto adapter = workflow_adapter(o, file, host);
    if (auto *error = adapter.error_if())
    {
        return Result<application::WorkflowPlanning>::failure(std::move(*error));
    }

    auto project = unreal_project(o, file.engine);
    if (auto *error = project.error_if())
    {
        return Result<application::WorkflowPlanning>::failure(std::move(*error));
    }

    auto source =
        o.providers.project_source({*project.value_if(), source_control::ProjectInspection::Workspace});
    if (auto *error = source.error_if())
    {
        return Result<application::WorkflowPlanning>::failure(std::move(*error));
    }

    auto observed = std::make_shared<UnrealWorkflowObservations>(UnrealWorkflowObservations{
        o, file, use, host, engine, std::move(*project.value_if()), std::move(*source.value_if())});
    return Result<application::WorkflowPlanning>::success(application::WorkflowPlanning{
        std::move(*adapter.value_if()), workflow_options(observed, operator_profile),
        observed->project_source.perforce, observed->project_source.workspace});
}
} // namespace dh::production
