#pragma once
#include "provisioning_types.hpp"
#include <functional>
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
    Cancelled
};

struct MachineInstallResult
{
    MachineInstallOutcome outcome;
    std::optional<unsigned long> exit_code{};
    std::string reason{};
    std::string diagnostics{};
    std::optional<environment::Observation> verified{};
};

MachineInstallResult install_machine_component(const MachineInstallAction &action,
                                               const MachinePolicyReader &current_policy,
                                               const MachineProbe &probe, const Cancellation &stop = {},
                                               bool already_launched = false);

// The caller supplies current operator policy, independently of the proposed action.
Outcome prepare(const Action &action, const std::filesystem::path &root, const Grants &grants,
                const Cancellation &stop = {});
} // namespace dh::provisioning
