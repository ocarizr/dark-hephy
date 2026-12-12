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

// The caller supplies current operator policy, independently of the proposed action.
Outcome prepare(const Action &action, const std::filesystem::path &root, const Grants &grants,
                const Cancellation &stop = {});
} // namespace dh::provisioning
