#include "production/workflow_observations.hpp"
#include <algorithm>
#include <result/throwing_boundary.hpp>
#include <unreal/environment.hpp>

namespace dh::production
{
using application::WorkflowUse;

namespace
{
struct UnrealWorkflowObservations
{
    const WorkflowOptions &o;
    const Definition &file;
    WorkflowUse use;
    HostTarget host;
    ObservedEngine &observed_engine;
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
    bool inspect_source_recipe = supports_unreal_source_setup(host) && !engine_root(o).empty();
    std::optional<source_control::EditorSource> editor_source{};
    QualifyBuildTarget discovery{};

    const UnrealEngineLifecycle *source_recipe_engine()
    {
        if (!inspect_source_recipe ||
            !environment::uses_engine_environment(application::workflow_environment_recipes(file), recipe))
        {
            return nullptr;
        }

        if (!observed_engine.lifecycle)
        {
            observed_engine.lifecycle =
                inspect_unreal_engine(require_engine_root(o), host, o.providers.engine_source);
        }

        return observed_engine.lifecycle->distribution == UnrealBuildDistribution::SourceBuilt
                   ? &*observed_engine.lifecycle
                   : nullptr;
    }

    const source_control::EditorSource &verified_editor_source()
    {
        if (!editor_source)
        {
            editor_source = dh::legacy::value_or_throw(o.providers.editor_distribution.inspect(
                unreal_project(o, file.engine), require_engine_root(o)));
        }

        return *editor_source;
    }

    Result<std::string> qualify(const build::BuildSpecification &spec, const ResolvedPackageOptions &package)
    {
        if (!discovery)
        {
            discovery = unreal_build_target_resolver(
                require_engine_root(o), unreal_project(o, file.engine), host,
                source_setup_requested || ugs_requested ||
                    (use != WorkflowUse::Run && source_recipe_engine() != nullptr),
                ugs_requested ? &observed_engine.lifecycle : nullptr,
                ugs_requested ? std::optional{verified_editor_source().engine} : std::nullopt,
                o.providers.engine_source);
        }

        return discovery(spec, package);
    }

    void require_unambiguous_legacy_target(const WorkflowEnvironment &selected)
    {
        const auto legacy_package = std::ranges::find_if(selected.steps, [](const auto &step) {
            return step.operation == Operation::Package && step.build && !step.build->target;
        });
        if (legacy_package != selected.steps.end() && !engine_root(o).empty())
        {
            const auto metadata =
                discover_unreal_targets(require_engine_root(o), unreal_project(o, file.engine), selected.host,
                                        source_setup_requested || ugs_requested ||
                                            (use != WorkflowUse::Run && source_recipe_engine() != nullptr),
                                        nullptr, o.providers.engine_source);
            const auto decision = metadata.qualify(legacy_package->build->specification);
            if (decision.eligibility == UnrealTargetEligibility::Ambiguous)
            {
                throw std::invalid_argument("Unreal target ambiguous: " + decision.diagnostic);
            }
        }
    }

    std::optional<EnvironmentInspection> inspect_engine_environment(const WorkflowEnvironment &selected,
                                                                    bool legacy)
    {
        const auto *source = source_recipe_engine();
        const bool legacy_source_run =
            use == WorkflowUse::Run && legacy && source && !matches_unreal_source_recipe(*source);
        if (source && !source_setup_requested && !legacy_source_run)
        {
            return inspect_workflow_environment(o, file, selected, true, false, source);
        }

        if (!observed_engine.lifecycle)
        {
            observed_engine.lifecycle =
                inspect_unreal_engine(require_engine_root(o), host, o.providers.engine_source);
        }

        if (use != WorkflowUse::Run && !o.engine.empty() &&
            !observed_engine.lifecycle->metadata_blocker.empty())
        {
            return EnvironmentInspection{.requirements = {},
                                         .unresolved_recipe = observed_engine.lifecycle->metadata_blocker};
        }

        if (source_setup_requested &&
            observed_engine.lifecycle->distribution == UnrealBuildDistribution::SourceBuilt)
        {
            auto preparation = inspect_unreal_source_setup(*observed_engine.lifecycle, host,
                                                           unreal_step_operations(selected.steps));
            auto evidence =
                inspect_workflow_environment(o, file, selected, true, !source, source, preparation.actions);
            if (source)
            {
                evidence.checkout_blocker = std::move(preparation.blocker);
            }
            else
            {
                evidence.unresolved_recipe = std::move(preparation.blocker);
            }

            evidence.engine_setup = std::move(preparation.actions);
            return evidence;
        }

        const auto blocker = source_operation_blocker(*observed_engine.lifecycle, selected.steps);
        if (!blocker.empty())
        {
            return EnvironmentInspection{.requirements = {}, .unresolved_recipe = blocker};
        }

        return std::nullopt;
    }

    std::optional<EnvironmentInspection> inspect(const WorkflowEnvironment &selected)
    {
        require_unambiguous_legacy_target(selected);
        const bool qualified_build = application::has_qualified_build(selected.steps);
        const bool legacy =
            !qualified_build && !selected.setup && selected.recipe == environment::engine_default_recipe;
        if (!engine_root(o).empty() && !selected.capabilities.empty())
        {
            if (auto evidence = inspect_engine_environment(selected, legacy))
            {
                return evidence;
            }
        }

        if (use == WorkflowUse::Doctor)
        {
            return inspect_workflow_environment(
                o, file, selected,
                o.detailed_environment || qualified_build ||
                    (observed_engine.lifecycle &&
                     observed_engine.lifecycle->distribution == UnrealBuildDistribution::SourceBuilt));
        }

        if (legacy && (use == WorkflowUse::Run || engine_root(o).empty()))
        {
            return std::nullopt;
        }

        auto evidence = inspect_workflow_environment(o, file, selected, true);
        if (legacy && !evidence.unresolved_recipe.empty())
        {
            return std::nullopt;
        }

        return evidence;
    }

    PackageNamingEvidence package_naming(const ResolvedBuild &build,
                                         std::span<const ContextInterpolation> parts)
    {
        const auto needs = [&](BuildContextVariable key) {
            return std::ranges::find(parts, key, &ContextInterpolation::key) != parts.end();
        };
        auto evidence = package_source_naming(project_source, needs(BuildContextVariable::Revision));
        if (needs(BuildContextVariable::EngineVersion) && !engine_root(o).empty())
        {
            if (!observed_engine.lifecycle)
            {
                observed_engine.lifecycle =
                    inspect_unreal_engine(require_engine_root(o), host, o.providers.engine_source);
            }

            if (observed_engine.lifecycle->version)
            {
                evidence.engine_version = environment::version_text(*observed_engine.lifecycle->version);
            }
        }

        if (needs(BuildContextVariable::Target) && !build.target && !engine_root(o).empty())
        {
            const auto targets =
                discover_unreal_targets(require_engine_root(o), unreal_project(o, file.engine), host,
                                        source_setup_requested || ugs_requested ||
                                            (use != WorkflowUse::Run && source_recipe_engine() != nullptr),
                                        nullptr, o.providers.engine_source);
            const auto selected = targets.qualify(build.specification);
            if (selected.target)
            {
                evidence.target = selected.target->name;
            }
        }

        return evidence;
    }
};
} // namespace

application::WorkflowPlanning observe_unreal_workflow(const WorkflowOptions &o, const Definition &file,
                                                      WorkflowUse use, ObservedEngine &engine,
                                                      OperatorProfile &operator_profile)
{
    const auto host = current_host_target();
    auto adapter = workflow_adapter(o, file, host);
    auto observed = std::make_shared<UnrealWorkflowObservations>(UnrealWorkflowObservations{
        o,
        file,
        use,
        host,
        engine,
        dh::legacy::value_or_throw(o.providers.project_source(
            {unreal_project(o, file.engine), source_control::ProjectInspection::Workspace})),
    });
    const auto source = observed->project_source.perforce;

    PlanningOptions options{
        .inspect = [observed](const auto &selected) { return observed->inspect(selected); },
        .qualify_build = [observed](const auto &spec,
                                    const auto &package) { return observed->qualify(spec, package); },
        .find_machine_installation =
            [&operator_profile](auto component, const auto &required) {
                const provisioning::MachineInstallPolicy no_policy;
                const auto *profile = operator_profile.get();
                return provisioning::preview_machine_install(component, required,
                                                             profile ? profile->machine_install : no_policy);
            },
        .inspect_package_naming = [observed](const auto &build,
                                             auto parts) { return observed->package_naming(build, parts); },
        .inspect_editor_source =
            [observed] { return editor_source_stamp(observed->verified_editor_source()); }};
    if (use != WorkflowUse::Doctor)
    {
        options.find_preparation = preparation_preview(operator_profile);
    }

    return {std::move(adapter), std::move(options), source, observed->project_source.workspace};
}
} // namespace dh::production
