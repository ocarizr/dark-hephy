#include "production/workflow_run.hpp"
#include "production/publication_run.hpp"
#include <algorithm>
#include <application/secret_access.hpp>
#include <environment/dependency_inspection.hpp>
#include <fstream>
#include <models/path_text.hpp>
#include <platform_contracts/effects.hpp>
#include <result/throwing_boundary.hpp>
#include <unreal/environment.hpp>
#include <unreal/package_evidence.hpp>

namespace dh::production
{
namespace
{
constexpr auto run_directory = "runs";
}

WorkflowRun::WorkflowRun(const WorkflowOptions &options, const Definition &definition,
                         const ResolvedPlan &resolved, const Destinations &authorized,
                         const OperatorProfile &profile, const UnrealEngineLifecycle *engine)
    : o(options), file(definition), plan(resolved), destinations(authorized), operator_profile(profile),
      source_engine(engine), environment(plan.environment()), process{{}, platform::cancellation_requested}
{
}

void WorkflowRun::locate_engine()
{
    const auto steps = plan.steps();
    has_engine_steps = std::ranges::any_of(steps, [&](const auto &step) {
        return !step.required_capabilities.empty() && !step.editor_bundle &&
               !ugs_build(steps, static_cast<size_t>(&step - steps.data()) + 1);
    });
    isolated_ugs = !has_engine_steps && std::ranges::any_of(steps, [](const auto &step) {
        return step.editor_bundle.has_value();
    });
    if (has_engine_steps)
    {
        if (environment.engine_setup.empty())
        {
            installed = locate_unreal(o, plan.engine(), plan.host(), plan.steps());
        }
        else
        {
            const auto project = unreal_project(o, plan.engine());
            if (project.extension() != unreal_project_extension || !fs::is_regular_file(project))
            {
                throw std::runtime_error("Missing Unreal project: " + generic_path_utf8(project));
            }
        }
    }
}

void WorkflowRun::select_output()
{
    const auto id = std::to_string(platform::WallClock::now().time_since_epoch().count());
    const bool perforce_package = std::ranges::any_of(plan.steps(), requires_project_snapshot);
    const auto default_parent = perforce_package ? fs::temp_directory_path() : o.file.parent_path();
    out = fs::absolute(o.out.empty() ? default_parent / state_directory / run_directory / id : o.out);
    if (perforce_package &&
        dh::legacy::value_or_throw(artifacts::contains_physical_path(
            fs::weakly_canonical(unreal_project(o, plan.engine()).parent_path()), fs::weakly_canonical(out))))
    {
        throw std::invalid_argument("Use a run output directory outside the verified Perforce project scope");
    }

    if (installed &&
        std::ranges::any_of(plan.steps(), [](const auto &step) { return !step.package.scenes.empty(); }))
    {
        dh::legacy::value_or_throw(dh::validate_unreal_package_output(installed->project, out));
    }

    resolved_out = fs::weakly_canonical(out);
    dependency_root = dh::legacy::value_or_throw(worker_dependency_root());
    if (overlaps_worker_files(resolved_out))
    {
        throw std::invalid_argument("Run output overlaps operator dependency files");
    }
}

bool WorkflowRun::overlaps_worker_files(const fs::path &path) const
{
    const auto overlaps = [&](const fs::path &protected_path) {
        return dh::legacy::value_or_throw(artifacts::contains_physical_path(path, protected_path)) ||
               dh::legacy::value_or_throw(artifacts::contains_physical_path(protected_path, path));
    };
    return (std::ranges::any_of(environment.requirements,
                                [](const auto &row) { return !row.dependency.from_engine; }) &&
            overlaps(fs::weakly_canonical(dependency_root))) ||
           std::ranges::any_of(environment.actions,
                               [&](const auto &action) { return overlaps(action.source); });
}

void WorkflowRun::validate_directory_store(const fs::path &store, const fs::path &project) const
{
    if (dh::legacy::value_or_throw(artifacts::contains_physical_path(store, resolved_out)) ||
        dh::legacy::value_or_throw(artifacts::contains_physical_path(resolved_out, store)) ||
        dh::legacy::value_or_throw(artifacts::contains_physical_path(store, fs::canonical(project))) ||
        overlaps_worker_files(store))
    {
        throw std::invalid_argument("Artifact store overlaps the run output, Unreal project or "
                                    "operator dependency files");
    }

    dh::legacy::value_or_throw(dh::validate_unreal_package_output(project, store));
}

EnvironmentInspection WorkflowRun::inspect_source() const
{
    require_machine_recovery_clear();
    // The isolated producer revalidates its source itself. This check refreshes the machine requirements.
    return inspect_source_handoff(
        o, file, plan,
        isolated_ugs ? *source_engine
                     : dh::legacy::value_or_throw(reinspect_unreal_source(*source_engine, plan.host())));
}

void WorkflowRun::prepare_output()
{
    stop_if_cancelled();
    if (source_engine && environment.recipe_version)
    {
        dh::legacy::value_or_throw(provisioning::verify_machine_requirements(inspect_source().requirements));
    }

    fs::create_directories(out.parent_path());
    if (!fs::create_directory(out))
    {
        throw std::runtime_error("Output directory already exists: " + out.string());
    }

    prepare_editor_resume();
}

void WorkflowRun::qualify_step(const ResolvedStep &step)
{
    if (step.build && step.build->target &&
        !ugs_build(plan.steps(), static_cast<size_t>(&step - plan.steps().data()) + 1))
    {
        const auto qualify =
            unreal_build_target_resolver(installed->tools.root, installed->project, plan.host(), false,
                                         nullptr, {}, o.providers.engine_source);
        if (dh::legacy::value_or_throw(qualify(step.build->specification, step.package)) !=
            *step.build->target)
        {
            throw std::runtime_error("The qualified Unreal target changed during the run");
        }
    }
}

void WorkflowRun::before_step() const
{
    if (source_engine)
    {
        require_machine_recovery_clear();
    }
}

int WorkflowRun::perform_secret(execution::Step &current)
{
    const auto &step = current.resolved();
    return consume_secret(operator_profile, o.file, plan.workflow(), current.index(), *step.secret, process);
}

void WorkflowRun::prepare_source(const EnvironmentPlan &selected_plan, EnvironmentRunReport &report)
{
    if (!source_engine || !plan.environment_selection().setup)
    {
        return;
    }

    if (!selected_plan.engine_setup.empty())
    {
        o.report.path({application::RunPathKind::SourceToolsPreparation, out / source_setup_directory});
    }

    const auto verify_prerequisites = [&](const UnrealEngineLifecycle &current) -> dh::Result<void> {
        try
        {
            require_machine_recovery_clear();
            if (selected_plan.recipe_version)
            {
                report.verification = inspect_source_handoff(o, file, plan, current);
                activate_environment(selected_plan, report.verification, process, true);
            }
        }
        catch (const std::runtime_error &error)
        {
            return dh::Result<void>::failure({dh::ErrorCode::DependencyFailure, error.what()});
        }
        catch (const std::logic_error &error)
        {
            return dh::Result<void>::failure({dh::ErrorCode::InvalidState, error.what()});
        }

        return dh::Result<void>::success();
    };
    dh::legacy::value_or_throw(prepare_unreal_source(
        *source_engine, plan.host(), unreal_step_operations(plan.steps()), selected_plan.engine_setup,
        out / source_setup_directory, process, verify_prerequisites));
    if (selected_plan.recipe_version)
    {
        report.verification = inspect_source();
        activate_environment(selected_plan, report.verification, process);
    }
}

void WorkflowRun::verify(const EnvironmentPlan &selected_plan)
{
    EnvironmentRunReport report;
    try
    {
        stop_if_cancelled();
        const bool setup = plan.environment_selection().setup;
        if (selected_plan.recipe_version)
        {
            report.verification = inspect_source();
            dh::legacy::value_or_throw(
                provisioning::verify_machine_requirements(report.verification.requirements));
        }

        prepare_workflow_dependencies(selected_plan.actions, operator_profile, report);
        stop_if_cancelled();
        if (!selected_plan.recipe_version)
        {
            report.verification = inspect_workflow_environment(o, file, plan.environment_selection(), true,
                                                               setup && source_engine != nullptr);
        }
        else
        {
            report.verification = inspect_source();
        }

        activate_environment(selected_plan, report.verification, process,
                             !selected_plan.engine_setup.empty());
        prepare_source(selected_plan, report);

        if (has_engine_steps)
        {
            revalidate_capabilities(plan, workflow_adapter(o, file, plan.host()));
            installed = locate_unreal(o, plan.engine(), plan.host(), plan.steps());
            for (const auto &step : plan.steps())
            {
                qualify_step(step);
            }
        }

        stop_if_cancelled();
    }
    catch (const std::exception &error)
    {
        write_environment_report(out, selected_plan, report, error.what());
        throw;
    }

    write_environment_report(out, selected_plan, report);
    o.report.path({application::RunPathKind::VerifiedEnvironment, out / environment_report_filename});
}

application::Outcome WorkflowRun::execute()
{
    locate_engine();
    select_output();
    validate_publications();
    prepare_output();
    execution::Effects effects{
        .verify_environment = [&](const auto &selected_plan) { verify(selected_plan); },
        .before_step = [&] { before_step(); },
        .secret = [&](auto &step) { return perform_secret(step); },
        .publish = [&](auto &step) { return perform_publish(step); },
        .engine = [&](auto &step) { return perform_engine(step); },
        .cancelled = platform::cancellation_requested};
    if (current_host_target() == HostTarget::Windows)
    {
        effects.editor = [&](auto &step) { return perform_editor(step); };
    }

    const auto result = application::execute_workflow(plan, effects);
    if (const auto outcome = workflow_outcome(result); outcome != application::Outcome::Complete)
    {
        return outcome;
    }

    o.report.path({application::RunPathKind::Success, out});
    return application::Outcome::Complete;
}

application::Outcome run(const WorkflowOptions &o, const Definition &file, const ResolvedPlan &plan,
                         const Destinations &destinations, const OperatorProfile &operator_profile,
                         const UnrealEngineLifecycle *source_engine)
{
    const auto &environment = plan.environment();
    if (application::environment_unready(environment))
    {
        o.report.environment(environment);
        o.report.notice(application::RunNotice::EnvironmentBlocked);
        return application::Outcome::Blocked;
    }

    if (current_host_target() != HostTarget::Windows && !environment.actions.empty())
    {
        o.report.environment(environment);
        o.report.notice(application::RunNotice::UnsupportedPreparation);
        return application::Outcome::Blocked;
    }

    return WorkflowRun(o, file, plan, destinations, operator_profile, source_engine).execute();
}
} // namespace dh::production
