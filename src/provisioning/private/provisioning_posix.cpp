#include "provisioning_detail.hpp"

namespace dh::provisioning
{
namespace fs = std::filesystem;

std::string detail::staged_source_identity(const fs::path &, const Cancellation &)
{
    return {};
}

Action detail::inspect_managed_payload(const environment::RequirementId &, environment::Version,
                                       const ManagedArchive &, const fs::path &, const fs::path &,
                                       const Cancellation &)
{
    throw Error(Failure::Unavailable, "Managed archive and installer preparation require Windows x64");
}

Action detail::inspect_managed_payload(const environment::RequirementId &, environment::Version,
                                       const UnattendedInstaller &, const fs::path &, const fs::path &,
                                       const Cancellation &)
{
    throw Error(Failure::Unavailable, "Managed archive and installer preparation require Windows x64");
}

std::optional<Unavailable> detail::machine_install_host_blocker()
{
    return Unavailable{Failure::Unavailable, "Managed machine installation requires Windows x64"};
}

bool has_machine_install_authority()
{
    return false;
}

std::string read_machine_install_profile(const fs::path &)
{
    throw Error(Failure::Unavailable, "Managed machine installation requires Windows x64");
}

std::optional<MachineInstallResult> run_machine_install_phase(std::span<const MachineComponent>,
                                                              const MachineInstallWork &,
                                                              const Cancellation &)
{
    return MachineInstallResult{
        MachineInstallOutcome::Failed, {}, "Managed machine installation requires Windows x64"};
}

std::optional<MachineInstallResult> machine_recovery_blocker()
{
    return {};
}

void detail::require_local_ntfs(const fs::path &)
{
}

std::string detail::machine_layout_identity(const fs::path &, const Cancellation &)
{
    throw Error(Failure::Unavailable, "Managed machine installation requires Windows x64");
}

Outcome prepare(const Action &, const fs::path &, const Grants &, const Cancellation &)
{
    throw Error(Failure::Unavailable, "Preparing dependencies requires Windows x64");
}
} // namespace dh::provisioning
