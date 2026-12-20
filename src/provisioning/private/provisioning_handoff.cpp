#include "darkhephy/provisioning/provisioning.hpp"
#include "provisioning_detail.hpp"
#include <algorithm>

namespace dh::provisioning
{
void verify_machine_requirements(std::span<const DependencyInspection> requirements)
{
    for (const auto &dependency : requirements)
    {
        if (dependency.scope == DependencyScope::Machine &&
            dependency.inspection.state != environment::InspectionState::satisfied)
        {
            throw std::runtime_error("Could not verify " + dependency.id.name + ": " +
                                     dependency.inspection.detected.detail);
        }
    }
}

namespace
{
void verify_install_plan(std::span<const DependencyInspection> fresh,
                         std::span<const MachineInstallAction> actions)
{
    for (const auto &dependency : fresh)
    {
        using enum environment::InspectionState;
        if (!dependency.machine_component || dependency.inspection.state == satisfied)
        {
            continue;
        }

        if (dependency.inspection.state != missing || std::ranges::none_of(actions, [&](const auto &action) {
                return action.install.scope.component == *dependency.machine_component;
            }))
        {
            throw std::runtime_error("The machine prerequisite " + dependency.id.name +
                                     " changed. Rerun doctor. " + dependency.inspection.detected.detail);
        }
    }
}

void verify_machine_scope(std::span<const PlannedDependency> planned_requirements,
                          std::span<const DependencyInspection> current)
{
    verify_machine_requirements(current);
    for (const auto &planned : planned_requirements)
    {
        if (planned.dependency.machine_component &&
            std::ranges::none_of(current, [&](const auto &dependency) {
                return dependency.machine_component == planned.dependency.machine_component &&
                       dependency.inspection.required == planned.dependency.inspection.required;
            }))
        {
            throw std::runtime_error("The source machine requirements changed. Rerun doctor");
        }
    }
}
} // namespace

std::vector<MachineComponent> machine_scope(std::span<const PlannedDependency> requirements)
{
    std::vector<MachineComponent> components;
    for (const auto &planned : requirements)
    {
        if (planned.dependency.machine_component)
        {
            components.push_back(*planned.dependency.machine_component);
        }
    }

    return components;
}

bool prepare_machine_requirements(std::span<const PlannedDependency> planned,
                                  std::span<const MachineInstallAction> actions,
                                  const MachineHandoff &handoff, const MachineInstall &install)
{
    verify_install_plan(handoff.inspect(), actions);
    std::vector<const MachineInstallRecipe *> completed_installers;
    for (const auto &action : actions)
    {
        const auto component = action.install.scope.component;
        const auto probe = [&](std::optional<environment::Version> exact) {
            return handoff.probe(component, exact);
        };
        const bool already_launched = std::ranges::any_of(completed_installers, [&](const auto *previous) {
            return action.install.shares_installer_with(*previous);
        });
        const auto result = install(action, handoff.policy, probe, already_launched);
        handoff.report(action, result);
        using enum MachineInstallOutcome;
        if (result.outcome != Installed && result.outcome != Reused)
        {
            return false;
        }

        if (result.outcome == Installed)
        {
            completed_installers.push_back(&action.install);
        }
    }

    verify_machine_scope(planned, handoff.inspect());
    return true;
}

std::optional<MachineInstallResult> detail::machine_recovery_gate(const MachineRecovery &record,
                                                                  const MachineBoot &current,
                                                                  bool machine_phase)
{
    using enum MachineInstallOutcome;
    using enum MachineRecoveryState;
    const bool interrupted = record.state == Installing;
    const bool restart = record.state == Restart;
    const bool crossed_boot =
        current.full &&
        (record.boot_sequence != 0 ? current.sequence > record.boot_sequence : current.id != record.boot);
    const auto code = restart ? std::optional{record.restart_code} : std::nullopt;
    if (restart && !crossed_boot)
    {
        return MachineInstallResult{
            RestartRequired, code, "Restart Windows on this worker, then rerun --managed-setup-only", {}, {},
            record.state};
    }

    if (interrupted && !crossed_boot)
    {
        return MachineInstallResult{
            machine_phase ? RestartRequired : Failed,
            {},
            machine_phase
                ? "The previous installer was interrupted. Restart Windows, then rerun --managed-setup-only"
                : "Installation is active or was interrupted. Wait for the managed phase or have an "
                  "administrator rerun --managed-setup-only to determine if a restart is needed",
            {},
            {},
            record.state};
    }

    if (!machine_phase)
    {
        return MachineInstallResult{
            Failed, code, "Run --managed-setup-only on this worker to re-probe and finish recovery",
            {},     {},   record.state};
    }

    return {};
}

} // namespace dh::provisioning
