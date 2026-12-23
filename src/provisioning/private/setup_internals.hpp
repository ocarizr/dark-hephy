#pragma once
#include <array>
#include <provisioning/preparation.hpp>

namespace dh::provisioning::detail
{
inline constexpr auto receipt_filename = ".darkhephy-preparation-v1";
inline constexpr auto cancellation_reason = "Dependency preparation was cancelled";

Result<Action> resolve(const environment::RequirementId &id, environment::Version version,
                       const std::filesystem::path &root, const Grants &grants,
                       const Cancellation &stop = {});
Result<Action> revalidate_action(const Action &action, const std::filesystem::path &root,
                                 const Grants &grants, const Cancellation &stop, std::string_view changed);
Result<std::filesystem::path> resolve_preparation_path(const std::filesystem::path &root,
                                                       const std::filesystem::path &path);
Result<std::filesystem::path> payload_file(const std::filesystem::path &file);
bool exists(const std::filesystem::path &path);
Result<void> require_local_ntfs(const std::filesystem::path &root);
Result<std::string> staged_source_identity(const std::filesystem::path &source, const Cancellation &stop);
Result<Action> inspect_managed_payload(const environment::RequirementId &id, environment::Version version,
                                       const ManagedArchive &payload, const std::filesystem::path &root,
                                       const std::filesystem::path &destination, const Cancellation &stop);
Result<Action> inspect_managed_payload(const environment::RequirementId &id, environment::Version version,
                                       const UnattendedInstaller &payload, const std::filesystem::path &root,
                                       const std::filesystem::path &destination, const Cancellation &stop);
std::optional<Unavailable> machine_install_host_blocker();
std::string machine_layout_identity(const std::filesystem::path &directory, const Cancellation &stop = {});
MachineInstallPreview select_machine_install(MachineComponent component,
                                             const environment::VersionConstraint &required,
                                             const MachineInstallPolicy &policy);

using MachineLauncher = std::function<MachineInstallResult()>;
MachineInstallResult execute_machine_install(const MachineInstallAction &action, const MachineProbe &probe,
                                             const MachineLauncher &launch, const Cancellation &stop,
                                             bool already_launched = false);

void check_cancellation(const Cancellation &stop);
std::string inventory(const std::filesystem::path &directory, bool installed, const Cancellation &stop = {},
                      bool flush = false);
Result<void> scan_archive(const std::filesystem::path &archive, const std::filesystem::path &destination = {},
                          const Cancellation &stop = {});
void run_installer(const std::filesystem::path &file, const std::filesystem::path &io,
                   const std::filesystem::path &installation, const Cancellation &stop);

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

Result<MachineRecovery> decode_machine_recovery(std::span<const unsigned long> data);

std::optional<MachineInstallResult> machine_recovery_gate(const MachineRecovery &record,
                                                          const MachineBoot &current, bool machine_phase);

inline constexpr unsigned long recovery_schema = 2;

constexpr bool installer_restart_exit(unsigned long code)
{
    // Win32 ERROR_SUCCESS_REBOOT_REQUIRED and ERROR_SUCCESS_REBOOT_INITIATED.
    return code == 3010 || code == 1641;
}

struct MachineJournalPort
{
    std::function<std::optional<MachineRecovery>()> read;
    std::function<void(const MachineRecovery &)> save;
    std::function<void()> clear;
};

void with_machine_journal(bool write, const std::function<void(const MachineJournalPort &)> &work);
void with_locked_machine_layout(const std::filesystem::path &file, const Cancellation &stop,
                                const std::function<void()> &work);
void with_installer_scratch(const std::filesystem::path &parent,
                            const std::function<void(const std::filesystem::path &)> &work);

void with_machine_install_lock(const wchar_t *name, bool protected_lock, const Cancellation &stop,
                               const std::function<void()> &work);

void verify_machine_install_inputs(const MachineInstallAction &action, const MachinePolicyReader &policy,
                                   const Cancellation &stop);

// Machine installer process primitive. The caller owns approval and locks its inputs.
MachineInstallResult run_machine_installer(const MachineInstallRecipe &recipe,
                                           const std::filesystem::path &scratch, const Cancellation &stop,
                                           const std::function<void()> &before_launch = {});
} // namespace dh::provisioning::detail
