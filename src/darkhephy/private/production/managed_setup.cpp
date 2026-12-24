#include "production/workflow_run.hpp"
#include <algorithm>
#include <environment/dependency_inspection.hpp>
#include <platform_contracts/effects.hpp>
#include <unreal/environment.hpp>

namespace dh::production
{
using application::environment_unready;
using application::Outcome;

FindPreparation preparation_preview(OperatorProfile &operator_profile)
{
    return [&operator_profile](const DependencyInspection &dependency) {
        return provisioning::preview_dependency(dependency, worker_dependency_root, [&] {
            auto loaded = operator_profile.get();
            if (auto *error = loaded.error_if())
            {
                return Result<provisioning::Grants>::failure(std::move(*error));
            }

            const auto *profile = *loaded.value_if();
            return Result<provisioning::Grants>::success(profile ? profile->preparation
                                                                 : provisioning::Grants{});
        });
    };
}

Outcome machine_outcome(provisioning::MachineInstallOutcome outcome)
{
    using enum provisioning::MachineInstallOutcome;
    switch (outcome)
    {
    case Installed:
    case Reused:
        return Outcome::Complete;
    case RestartRequired:
        return Outcome::RestartRequired;
    default:
        return Outcome::Blocked;
    }
}

Result<void> record_machine_recovery(const WorkflowOptions &o, provisioning::MachineInstallResult evidence)
{
    auto reason = evidence.reason;
    if (o.recovery)
    {
        o.recovery->emplace(std::move(evidence));
    }

    return Result<void>::failure({ErrorCode::Unavailable, std::move(reason)});
}

Result<void> require_machine_recovery_clear(const WorkflowOptions &o)
{
    auto recovery = provisioning::machine_recovery_blocker();
    if (auto *error = recovery.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (auto &blocked = *recovery.value_if())
    {
        return record_machine_recovery(o, std::move(*blocked));
    }

    return Result<void>::success();
}

Result<EnvironmentInspection> inspect_source_handoff(const WorkflowOptions &o, const Definition &file,
                                                     const ResolvedPlan &plan,
                                                     const UnrealEngineLifecycle &engine)
{
    const auto &environment = plan.environment();
    auto inspection = inspect_workflow_environment(o, file, plan.environment_selection(), true, false,
                                                   &engine, environment.engine_setup);
    if (!inspection)
    {
        return inspection;
    }

    if (!inspection.value_if()->unresolved_recipe.empty())
    {
        return Result<EnvironmentInspection>::failure(
            {ErrorCode::Unavailable, std::move(inspection.value_if()->unresolved_recipe)});
    }

    if (inspection.value_if()->recipe_version != environment.recipe_version)
    {
        return Result<EnvironmentInspection>::failure(
            {ErrorCode::InvalidState, "The Unreal source recipe changed. Rerun doctor"});
    }

    return inspection;
}

namespace
{
Result<Outcome> standard_worker_setup(
    const WorkflowOptions &o, const EnvironmentPlan &environment,
    const std::function<Result<std::vector<DependencyInspection>>()> &inspect)
{
    auto clear = require_machine_recovery_clear(o);
    if (auto *error = clear.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    if (environment.machine_installs.empty() && !environment_unready(environment))
    {
        auto current = inspect();
        if (auto *error = current.error_if())
        {
            return Result<Outcome>::failure(std::move(*error));
        }

        auto verified = provisioning::verify_machine_requirements(*current.value_if());
        if (auto *error = verified.error_if())
        {
            return Result<Outcome>::failure(std::move(*error));
        }

        auto reported = o.report.notice(application::RunNotice::AlreadyPrepared);
        if (auto *error = reported.error_if())
        {
            return Result<Outcome>::failure(std::move(*error));
        }

        return Result<Outcome>::success(Outcome::Complete);
    }

    if (environment_unready(environment))
    {
        auto reported = o.report.environment(environment);
        if (auto *error = reported.error_if())
        {
            return Result<Outcome>::failure(std::move(*error));
        }
    }

    auto notice = o.report.notice(application::RunNotice::AdministratorRequired);
    if (auto *error = notice.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    return Result<Outcome>::success(Outcome::Blocked);
}

Result<std::vector<DependencyInspection>> inspect_machine(const WorkflowOptions &o, const Definition &file,
                                                          const ResolvedPlan &plan,
                                                          const UnrealEngineLifecycle &source)
{
    auto current = reinspect_unreal_source(source, plan.host());
    if (auto *error = current.error_if())
    {
        return Result<std::vector<DependencyInspection>>::failure(std::move(*error));
    }

    auto inspection = inspect_source_handoff(o, file, plan, *current.value_if());
    if (auto *error = inspection.error_if())
    {
        return Result<std::vector<DependencyInspection>>::failure(std::move(*error));
    }

    return Result<std::vector<DependencyInspection>>::success(std::move(inspection.value_if()->requirements));
}

Result<environment::Inspection> probe_machine(const WorkflowOptions &o, const Definition &file,
                                              const ResolvedPlan &plan, const UnrealEngineLifecycle &source,
                                              provisioning::MachineComponent component,
                                              std::optional<environment::Version> exact)
{
    auto current = reinspect_unreal_source(source, plan.host());
    if (auto *error = current.error_if())
    {
        return Result<environment::Inspection>::failure(std::move(*error));
    }

    auto inspection = inspect_source_handoff(o, file, plan, *current.value_if());
    if (auto *error = inspection.error_if())
    {
        return Result<environment::Inspection>::failure(std::move(*error));
    }

    const auto &requirements = inspection.value_if()->requirements;
    const auto found = std::ranges::find_if(requirements, [&](const auto &dependency) {
        return dependency.scope == DependencyScope::Machine && dependency.machine_component == component;
    });
    if (found == requirements.end())
    {
        return Result<environment::Inspection>::failure(
            {ErrorCode::InvalidState, "The source recipe or machine requirement changed. Rerun doctor"});
    }

    if (exact)
    {
        return Result<environment::Inspection>::success(environment::inspect(
            found->inspection.required,
            observe_unreal_source_requirement(*current.value_if(), found->id,
                                              environment::VersionConstraint::exact(*exact),
                                              UnrealSourceProbeScope::MachineHandoff)));
    }

    return Result<environment::Inspection>::success(found->inspection);
}

Result<Outcome> install_machine_requirements(const WorkflowOptions &o, const ResolvedPlan &plan,
                                             const provisioning::MachineHandoff &handoff, Outcome &status)
{
    const auto &environment = plan.environment();
    auto watching = platform::watch_cancellation();
    if (auto *error = watching.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    const auto work = [&](const provisioning::MachineInstall &install) -> Result<bool> {
        if (environment_unready(environment))
        {
            auto reported = o.report.environment(environment);
            if (auto *error = reported.error_if())
            {
                return Result<bool>::failure(std::move(*error));
            }

            status = Outcome::Blocked;
            return Result<bool>::success(false);
        }

        return provisioning::prepare_machine_requirements(environment.requirements,
                                                          environment.machine_installs, handoff, install);
    };

    const auto components = provisioning::machine_scope(environment.requirements);
    if (auto blocker =
            provisioning::run_machine_install_phase(components, work, platform::cancellation_requested))
    {
        auto stopped = record_machine_recovery(o, std::move(*blocker));
        return Result<Outcome>::failure(std::move(*stopped.error_if()));
    }

    if (status == Outcome::Complete)
    {
        const auto notice = environment.machine_installs.empty()
                                ? application::RunNotice::AlreadyPrepared
                                : application::RunNotice::MachinePrerequisitesVerified;
        auto reported = o.report.notice(notice);
        if (auto *error = reported.error_if())
        {
            return Result<Outcome>::failure(std::move(*error));
        }
    }

    return Result<Outcome>::success(status);
}
} // namespace

Result<Outcome> run_machine_setup(const WorkflowOptions &o, const Definition &file, const ResolvedPlan &plan,
                                  const OperatorProfile &profile, const UnrealEngineLifecycle *source)
{
    const auto &environment = plan.environment();
    if (!plan.environment_selection().setup || !environment.recipe_version || !source)
    {
        auto reported = o.report.notice(application::RunNotice::SetupWorkflowRequired);
        if (auto *error = reported.error_if())
        {
            return Result<Outcome>::failure(std::move(*error));
        }

        return Result<Outcome>::success(Outcome::Blocked);
    }

    const auto inspect = [&] { return inspect_machine(o, file, plan, *source); };
    auto authority = provisioning::has_machine_install_authority();
    if (auto *error = authority.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    if (!*authority.value_if())
    {
        return standard_worker_setup(o, environment, inspect);
    }

    if (!o.managed_setup_only)
    {
        auto clear = require_machine_recovery_clear(o);
        if (auto *error = clear.error_if())
        {
            return Result<Outcome>::failure(std::move(*error));
        }

        auto reported = o.report.notice(application::RunNotice::IsolatedSetupRequired);
        if (auto *error = reported.error_if())
        {
            return Result<Outcome>::failure(std::move(*error));
        }

        return Result<Outcome>::success(Outcome::Blocked);
    }

    auto status = Outcome::Complete;
    const provisioning::MachineHandoff handoff{
        inspect,
        [&](provisioning::MachineComponent component, std::optional<environment::Version> exact) {
            return probe_machine(o, file, plan, *source, component, exact);
        },
        [&] { return profile.current_machine_install(); },
        [&](const provisioning::MachineInstallAction &action,
            const provisioning::MachineInstallResult &result) {
            auto reported = o.report.machine_install(action, result);
            if (auto *error = reported.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            status = machine_outcome(result.outcome);
            return Result<void>::success();
        }};
    return install_machine_requirements(o, plan, handoff, status);
}
} // namespace dh::production
