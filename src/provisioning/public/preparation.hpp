#pragma once
#include <functional>
#include <platform_contracts/process.hpp>
#include <provisioning/dependency_specs.hpp>
#include <span>
#include <stdexcept>

namespace dh::provisioning
{
enum class Outcome
{
    Installed,
    Reused
};

class Error : public std::runtime_error
{
  public:
    Error(Failure failure, std::string reason) : std::runtime_error(std::move(reason)), failure(failure)
    {
    }

    Failure failure;
};

// Resolves operator policy and inspects input without executing or writing anything.
Preview preview(const environment::RequirementId &id, const environment::VersionConstraint &required,
                const std::filesystem::path &root, const Grants &grants);

MachineInstallPreview preview_machine_install(MachineComponent component,
                                              const environment::VersionConstraint &required,
                                              const MachineInstallPolicy &policy);

// A nonempty cancellation callback returns true when preparation should stop.
using Cancellation = std::function<bool()>;

// Read-only token query. The worker must already be an elevated administrator.
bool has_machine_install_authority();
std::string read_machine_install_profile(const std::filesystem::path &path);

using MachinePolicyReader = std::function<MachineInstallPolicy()>;
// An exact verification may prefer the approved version over other compatible installs.
using MachineProbe = std::function<environment::Inspection(std::optional<environment::Version>)>;

enum class MachineInstallOutcome
{
    Installed,
    Reused,
    RestartRequired,
    Failed,
    Cancelled,
    Interrupted
};

enum class MachineRecoveryState : unsigned
{
    Installing = 1,
    Partial,
    CancelledInstall,
    Restart
};

struct MachineInstallResult
{
    MachineInstallOutcome outcome;
    std::optional<unsigned long> exit_code{};
    std::string reason{};
    std::string diagnostics{};
    std::optional<environment::Observation> verified{};
    std::optional<MachineRecoveryState> recovery{};
};

using MachineInstall = std::function<MachineInstallResult(
    const MachineInstallAction &, const MachinePolicyReader &, const MachineProbe &, bool)>;
// Return true from the work callback only after fresh verification of the entire machine handoff.
using MachineInstallWork = std::function<bool(const MachineInstall &)>;
std::optional<MachineInstallResult> run_machine_install_phase(std::span<const MachineComponent> components,
                                                              const MachineInstallWork &work,
                                                              const Cancellation &stop = {});

// A read-only barrier for source workflow execution on the standard worker.
std::optional<MachineInstallResult> machine_recovery_blocker();

// The caller supplies current operator policy, independently of the proposed action.
Result<Outcome> prepare(const Action &action, const std::filesystem::path &root, const Grants &grants,
                        const Cancellation &stop = {});

struct PreparationRecord
{
    const Action *action; // Borrows the action from the input plan.
    std::variant<Outcome, Unavailable> result;
};

using RootReader = std::function<Result<std::filesystem::path>()>;
using GrantsReader = std::function<Result<Grants>()>;

Result<Preview> preview_dependency(const DependencyInspection &dependency, const RootReader &root,
                                   const GrantsReader &read_grants);

Result<void> prepare_dependencies(std::span<const Action> actions, const RootReader &root,
                                  const GrantsReader &read_grants, std::vector<PreparationRecord> &records,
                                  const Cancellation &cancelled = {});

Result<void> activate_dependencies(std::span<const PlannedDependency> planned,
                                   std::span<const DependencyInspection> verified,
                                   std::string_view unresolved_recipe, const RootReader &read_root,
                                   platform::ProcessContext &process, bool checkout_pending = false);

struct MachineHandoff
{
    std::function<std::vector<DependencyInspection>()> inspect;
    std::function<environment::Inspection(MachineComponent, std::optional<environment::Version>)> probe;
    MachinePolicyReader policy;
    std::function<void(const MachineInstallAction &, const MachineInstallResult &)> report;
};

Result<void> verify_machine_requirements(std::span<const DependencyInspection> requirements);
std::vector<MachineComponent> machine_scope(std::span<const PlannedDependency> requirements);

// The host invokes this work under its machine lock. A false result leaves recovery incomplete.
Result<bool> prepare_machine_requirements(std::span<const PlannedDependency> planned,
                                          std::span<const MachineInstallAction> actions,
                                          const MachineHandoff &handoff, const MachineInstall &install);
} // namespace dh::provisioning
