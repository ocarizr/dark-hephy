#include "production/workflow_run.hpp"
#include "production/publication_run.hpp"
#include <algorithm>
#include <application/secret_access.hpp>
#include <environment/dependency_inspection.hpp>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/publication_paths.hpp>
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

Result<void> WorkflowRun::locate_engine()
{
    const auto steps = plan.steps();
    has_engine_steps = std::ranges::any_of(steps, [&](const auto &step) {
        return !step.required_capabilities.empty() && !step.editor_bundle &&
               !ugs_build(steps, static_cast<size_t>(&step - steps.data()) + 1);
    });
    isolated_ugs = !has_engine_steps && std::ranges::any_of(steps, [](const auto &step) {
        return step.editor_bundle.has_value();
    });
    if (!has_engine_steps)
    {
        return Result<void>::success();
    }

    if (environment.engine_setup.empty())
    {
        auto engine = locate_unreal(o, plan.engine(), plan.host(), plan.steps());
        if (auto *error = engine.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        installed = std::move(*engine.value_if());
        return Result<void>::success();
    }

    auto resolved = unreal_project(o, plan.engine());
    if (auto *error = resolved.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &project = *resolved.value_if();
    if (project.extension() == unreal_project_extension)
    {
        auto regular = filesystem_test(project, fs::is_regular_file);
        if (auto *error = regular.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*regular.value_if())
        {
            return Result<void>::success();
        }
    }

    auto display = platform::generic_path_to_utf8(project);
    if (auto *error = display.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::failure({ErrorCode::NotFound, "Missing Unreal project: " + *display.value_if()});
}

Result<void> WorkflowRun::verify_perforce_output() const
{
    auto project = unreal_project(o, plan.engine());
    if (auto *error = project.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto scope =
        resolve_workflow_path(project.value_if()->parent_path(), fs::weakly_canonical, "weakly_canonical");
    if (auto *error = scope.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto candidate = resolve_workflow_path(out, fs::weakly_canonical, "weakly_canonical");
    if (auto *error = candidate.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto inside = artifacts::contains_physical_path(*scope.value_if(), *candidate.value_if());
    if (auto *error = inside.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*inside.value_if())
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput,
             "Use a run output directory outside the verified Perforce project scope"});
    }

    return Result<void>::success();
}

Result<void> WorkflowRun::select_output()
{
    const auto id = std::to_string(platform::WallClock::now().time_since_epoch().count());
    const bool perforce_package = std::ranges::any_of(plan.steps(), requires_project_snapshot);
    auto parent = o.file.parent_path();
    if (perforce_package)
    {
        std::error_code status;
        parent = fs::temp_directory_path(status);
        if (status)
        {
            return Result<void>::failure(
                {ErrorCode::IoFailure, fs::filesystem_error("temp_directory_path", status).what()});
        }
    }

    auto absolute = resolve_workflow_path(
        o.out.empty() ? parent / state_directory / run_directory / id : o.out, fs::absolute, "absolute");
    if (auto *error = absolute.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    out = std::move(*absolute.value_if());
    if (perforce_package)
    {
        auto perforce_output = verify_perforce_output();
        if (auto *error = perforce_output.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    if (installed &&
        std::ranges::any_of(plan.steps(), [](const auto &step) { return !step.package.scenes.empty(); }))
    {
        auto valid = validate_unreal_package_output(installed->project, out);
        if (auto *error = valid.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto resolved = resolve_workflow_path(out, fs::weakly_canonical, "weakly_canonical");
    if (auto *error = resolved.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto worker_root = worker_dependency_root();
    if (auto *error = worker_root.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    resolved_out = std::move(*resolved.value_if());
    dependency_root = std::move(*worker_root.value_if());
    auto overlap = overlaps_worker_files(resolved_out);
    if (auto *error = overlap.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*overlap.value_if())
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Run output overlaps operator dependency files"});
    }

    return Result<void>::success();
}

Result<bool> WorkflowRun::overlaps_worker_files(const fs::path &path) const
{
    if (std::ranges::any_of(environment.requirements,
                            [](const auto &row) { return !row.dependency.from_engine; }))
    {
        auto root = resolve_workflow_path(dependency_root, fs::weakly_canonical, "weakly_canonical");
        if (auto *error = root.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        auto overlap = paths_overlap(path, *root.value_if());
        if (!overlap || *overlap.value_if())
        {
            return overlap;
        }
    }

    for (const auto &action : environment.actions)
    {
        auto overlap = paths_overlap(path, action.source);
        if (!overlap || *overlap.value_if())
        {
            return overlap;
        }
    }

    return Result<bool>::success(false);
}

Result<void> WorkflowRun::validate_directory_store(const fs::path &store, const fs::path &project) const
{
    constexpr auto denied =
        "Artifact store overlaps the run output, Unreal project or operator dependency files";
    auto output = paths_overlap(store, resolved_out);
    if (auto *error = output.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*output.value_if())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, denied});
    }

    auto descriptor = resolve_workflow_path(project, fs::canonical, "canonical");
    if (auto *error = descriptor.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto contains = artifacts::contains_physical_path(store, *descriptor.value_if());
    if (auto *error = contains.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*contains.value_if())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, denied});
    }

    auto worker = overlaps_worker_files(store);
    if (auto *error = worker.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*worker.value_if())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, denied});
    }

    return validate_unreal_package_output(project, store);
}

Result<void> WorkflowRun::prepare_output()
{
    auto active = check_stop();
    if (auto *error = active.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (source_engine && environment.recipe_version)
    {
        auto source = inspect_source();
        if (auto *error = source.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto machine = provisioning::verify_machine_requirements(source.value_if()->requirements);
        if (auto *error = machine.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    std::error_code status;
    fs::create_directories(out.parent_path(), status);
    if (status)
    {
        return Result<void>::failure(filesystem_failure("create_directories", out.parent_path(), status));
    }

    if (!fs::create_directory(out, status))
    {
        if (status)
        {
            return Result<void>::failure(filesystem_failure("create_directory", out, status));
        }

        auto display = platform::path_to_utf8(out);
        if (auto *error = display.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return Result<void>::failure(
            {ErrorCode::InvalidState, "Output directory already exists: " + *display.value_if()});
    }

    return prepare_editor_resume();
}

Result<void> WorkflowRun::qualify_step(const ResolvedStep &step)
{
    if (step.build && step.build->target &&
        !ugs_build(plan.steps(), static_cast<size_t>(&step - plan.steps().data()) + 1))
    {
        const auto qualify =
            unreal_build_target_resolver(installed->tools.root, installed->project, plan.host(), false,
                                         nullptr, {}, o.providers.engine_source);
        auto target = qualify(step.build->specification, step.package);
        if (auto *error = target.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*target.value_if() != *step.build->target)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidState, "The qualified Unreal target changed during the run"});
        }
    }

    return Result<void>::success();
}

Result<int> WorkflowRun::perform_secret(execution::Step &current)
{
    const auto &step = current.resolved();
    return consume_secret(operator_profile, o.file, plan.workflow(), current.index(), *step.secret, process);
}

Result<void> WorkflowRun::refresh_engine()
{
    auto adapter = workflow_adapter(o, file, plan.host());
    if (auto *error = adapter.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto capabilities = revalidate_capabilities(plan, *adapter.value_if());
    if (auto *error = capabilities.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto engine = locate_unreal(o, plan.engine(), plan.host(), plan.steps());
    if (auto *error = engine.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    installed = std::move(*engine.value_if());
    return Result<void>::success();
}

Result<application::Outcome> WorkflowRun::execute()
{
    auto located = locate_engine();
    if (auto *error = located.error_if())
    {
        return Result<application::Outcome>::failure(std::move(*error));
    }

    auto selected = select_output();
    if (auto *error = selected.error_if())
    {
        return Result<application::Outcome>::failure(std::move(*error));
    }

    auto authorized = validate_publications();
    if (auto *error = authorized.error_if())
    {
        return Result<application::Outcome>::failure(std::move(*error));
    }

    auto prepared = prepare_output();
    if (auto *error = prepared.error_if())
    {
        return Result<application::Outcome>::failure(std::move(*error));
    }

    execution::Effects effects{
        .verify_environment = [&](const auto &selected_plan) { return verify(selected_plan); },
        .before_step = [&] { return before_step(); },
        .secret = [&](auto &step) { return perform_secret(step); },
        .publish = [&](auto &step) { return perform_publish(step); },
        .engine = [&](auto &step) { return perform_engine(step); },
        .cancelled = platform::cancellation_requested};
    if (current_host_target() == HostTarget::Windows)
    {
        effects.editor = [&](auto &step) { return perform_editor(step); };
    }

    auto outcome = workflow_outcome(application::execute_workflow(plan, effects));
    if (!outcome || *outcome.value_if() != application::Outcome::Complete)
    {
        return outcome;
    }

    auto reported = o.report.path({application::RunPathKind::Success, out});
    if (auto *error = reported.error_if())
    {
        return Result<application::Outcome>::failure(std::move(*error));
    }

    return outcome;
}

Result<application::Outcome> run(const WorkflowOptions &o, const Definition &file, const ResolvedPlan &plan,
                                 const Destinations &destinations, const OperatorProfile &operator_profile,
                                 const UnrealEngineLifecycle *source_engine)
{
    const auto &environment = plan.environment();
    if (application::environment_unready(environment))
    {
        auto reported = o.report.environment(environment);
        if (auto *error = reported.error_if())
        {
            return Result<application::Outcome>::failure(std::move(*error));
        }

        auto notice = o.report.notice(application::RunNotice::EnvironmentBlocked);
        if (auto *error = notice.error_if())
        {
            return Result<application::Outcome>::failure(std::move(*error));
        }

        return Result<application::Outcome>::success(application::Outcome::Blocked);
    }

    if (current_host_target() != HostTarget::Windows && !environment.actions.empty())
    {
        auto reported = o.report.environment(environment);
        if (auto *error = reported.error_if())
        {
            return Result<application::Outcome>::failure(std::move(*error));
        }

        auto notice = o.report.notice(application::RunNotice::UnsupportedPreparation);
        if (auto *error = notice.error_if())
        {
            return Result<application::Outcome>::failure(std::move(*error));
        }

        return Result<application::Outcome>::success(application::Outcome::Blocked);
    }

    return WorkflowRun(o, file, plan, destinations, operator_profile, source_engine).execute();
}
} // namespace dh::production
