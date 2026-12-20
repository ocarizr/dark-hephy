#pragma once
#include "darkhephy/provisioning/provisioning.hpp"
#include <array>

namespace dh::provisioning::detail
{
inline constexpr auto receipt_filename = ".darkhephy-preparation-v1";
inline constexpr auto cancellation_reason = "Dependency preparation was cancelled";

Action resolve(const environment::RequirementId &id, environment::Version version,
               const std::filesystem::path &root, const Grants &grants, const Cancellation &stop = {});
bool exists(const std::filesystem::path &path);
void require_local_ntfs(const std::filesystem::path &root);
std::optional<Unavailable> machine_install_host_blocker();
std::string machine_layout_identity(const std::filesystem::path &directory, const Cancellation &stop = {});
MachineInstallPreview select_machine_install(MachineComponent component,
                                             const environment::VersionConstraint &required,
                                             const MachineInstallPolicy &policy);

using MachineLauncher = std::function<MachineInstallResult()>;
MachineInstallResult execute_machine_install(const MachineInstallAction &action, const MachineProbe &probe,
                                             const MachineLauncher &launch, const Cancellation &stop,
                                             bool already_launched = false);

#ifdef _WIN32
void check_cancellation(const Cancellation &stop);
std::string inventory(const std::filesystem::path &directory, bool installed, const Cancellation &stop = {},
                      bool flush = false);
void scan_archive(const std::filesystem::path &archive, const std::filesystem::path &destination = {},
                  const Cancellation &stop = {});
void run_installer(const std::filesystem::path &file, const std::filesystem::path &io,
                   const std::filesystem::path &installation, const Cancellation &stop);
#endif

using MachineBootId = std::array<unsigned, 4>;
using MachineRecoveryData = std::array<unsigned long, 9>;

struct MachineBoot
{
    MachineBootId id;
    unsigned long sequence;
    bool full;
};

MachineBoot current_machine_boot();

struct MachineRecovery
{
    MachineRecoveryState state;
    MachineBootId boot;
    unsigned long restart_code{};
    unsigned components{};
    unsigned long boot_sequence{};
};

MachineRecovery decode_machine_recovery(std::span<const unsigned long> data);

std::optional<MachineInstallResult> machine_recovery_gate(const MachineRecovery &record,
                                                          const MachineBoot &current, bool machine_phase);

#if defined(_WIN32) && defined(_M_X64)
void with_machine_install_lock(const wchar_t *name, bool protected_lock, const Cancellation &stop,
                               const std::function<void()> &work);

void verify_machine_install_inputs(const MachineInstallAction &action, const MachinePolicyReader &policy,
                                   const Cancellation &stop);

// Machine installer process primitive. The caller owns approval and locks its inputs.
MachineInstallResult run_machine_installer(const MachineInstallRecipe &recipe,
                                           const std::filesystem::path &scratch, const Cancellation &stop,
                                           const std::function<void()> &before_launch = {});
#endif
} // namespace dh::provisioning::detail
