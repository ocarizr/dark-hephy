#include "production/environment_run.hpp"
#include "production/workflow_runtime.hpp"
#include <algorithm>
#include <environment/dependency_inspection.hpp>
#include <platform_contracts/effects.hpp>
#include <result/throwing_boundary.hpp>
#include <unreal/environment.hpp>

namespace dh::production
{
using application::environment_unready;
using application::Outcome;

FindPreparation preparation_preview(OperatorProfile &operator_profile)
{
    return [&operator_profile](const DependencyInspection &dependency) {
        return dh::legacy::value_or_throw(
            provisioning::preview_dependency(dependency, worker_dependency_root, [&] {
                return read_preparation_grants([&]() -> std::optional<HostProfile> {
                    const auto *profile = operator_profile.get();
                    return profile ? std::optional(*profile) : std::nullopt;
                });
            }));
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

void require_machine_recovery_clear()
{
    if (auto blocker = dh::legacy::value_or_throw(provisioning::machine_recovery_blocker()))
    {
        throw application::MachineRecoveryBlocked(std::move(*blocker));
    }
}

EnvironmentInspection inspect_source_handoff(const WorkflowOptions &o, const Definition &file,
                                             const ResolvedPlan &plan, const UnrealEngineLifecycle &engine)
{
    const auto &environment = plan.environment();
    auto inspection = inspect_workflow_environment(o, file, plan.environment_selection(), true, false,
                                                   &engine, environment.engine_setup);
    if (!inspection.unresolved_recipe.empty())
    {
        throw std::runtime_error(inspection.unresolved_recipe);
    }

    if (inspection.recipe_version != environment.recipe_version)
    {
        throw std::runtime_error("The Unreal source recipe changed. Rerun doctor");
    }

    return inspection;
}

namespace
{
Outcome standard_worker_setup(const WorkflowOptions &o, const EnvironmentPlan &environment,
                              const std::function<EnvironmentInspection()> &inspect)
{
    require_machine_recovery_clear();
    if (environment.machine_installs.empty() && !environment_unready(environment))
    {
        dh::legacy::value_or_throw(provisioning::verify_machine_requirements(inspect().requirements));
        o.report.notice(application::RunNotice::AlreadyPrepared);
        return Outcome::Complete;
    }

    if (environment_unready(environment))
    {
        o.report.environment(environment);
    }

    o.report.notice(application::RunNotice::AdministratorRequired);
    return Outcome::Blocked;
}
} // namespace

Outcome run_machine_setup(const WorkflowOptions &o, const Definition &file, const ResolvedPlan &plan,
                          const OperatorProfile &profile, const UnrealEngineLifecycle *source)
{
    const auto &environment = plan.environment();
    if (!plan.environment_selection().setup || !environment.recipe_version || !source)
    {
        o.report.notice(application::RunNotice::SetupWorkflowRequired);
        return Outcome::Blocked;
    }

    const auto inspect = [&] {
        return inspect_source_handoff(
            o, file, plan, dh::legacy::value_or_throw(reinspect_unreal_source(*source, plan.host())));
    };
    if (!dh::legacy::value_or_throw(provisioning::has_machine_install_authority()))
    {
        return standard_worker_setup(o, environment, inspect);
    }

    if (!o.managed_setup_only)
    {
        require_machine_recovery_clear();
        o.report.notice(application::RunNotice::IsolatedSetupRequired);
        return Outcome::Blocked;
    }

    dh::legacy::value_or_throw(platform::watch_cancellation());
    auto status = Outcome::Complete;
    const auto work = [&](const provisioning::MachineInstall &install) {
        if (environment_unready(environment))
        {
            o.report.environment(environment);
            status = Outcome::Blocked;
            return false;
        }

        const provisioning::MachineHandoff handoff{
            [&] { return inspect().requirements; },
            [&](provisioning::MachineComponent component, std::optional<environment::Version> exact) {
                const auto current =
                    dh::legacy::value_or_throw(reinspect_unreal_source(*source, plan.host()));
                const auto inspected = inspect_source_handoff(o, file, plan, current);
                const auto found = std::ranges::find_if(inspected.requirements, [&](const auto &dependency) {
                    return dependency.scope == DependencyScope::Machine &&
                           dependency.machine_component == component;
                });
                if (found == inspected.requirements.end())
                {
                    throw std::runtime_error(
                        "The source recipe or machine requirement changed. Rerun doctor");
                }

                if (exact)
                {
                    return environment::inspect(
                        found->inspection.required,
                        observe_unreal_source_requirement(current, found->id,
                                                          environment::VersionConstraint::exact(*exact),
                                                          UnrealSourceProbeScope::MachineHandoff));
                }

                return found->inspection;
            },
            [&] { return profile.current_machine_install(); },
            [&](const provisioning::MachineInstallAction &action,
                const provisioning::MachineInstallResult &result) {
                o.report.machine_install(action, result);
                status = machine_outcome(result.outcome);
            }};
        return dh::legacy::value_or_throw(provisioning::prepare_machine_requirements(
            environment.requirements, environment.machine_installs, handoff, install));
    };

    const auto components = provisioning::machine_scope(environment.requirements);
    if (const auto blocker =
            provisioning::run_machine_install_phase(components, work, platform::cancellation_requested))
    {
        throw application::MachineRecoveryBlocked(*blocker);
    }

    if (status == Outcome::Complete)
    {
        if (environment.machine_installs.empty())
        {
            o.report.notice(application::RunNotice::AlreadyPrepared);
        }
        else
        {
            o.report.notice(application::RunNotice::MachinePrerequisitesVerified);
        }
    }

    return status;
}
} // namespace dh::production
