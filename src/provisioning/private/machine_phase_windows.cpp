#include "setup_internals.hpp"
#include <algorithm>
#include <artifacts/publication_compatibility.hpp>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/legacy/paths.hpp>

namespace dh::provisioning
{
namespace fs = std::filesystem;

namespace
{
constexpr unsigned long legacy_recovery_schema = 1;
constexpr std::size_t legacy_recovery_words = 8;

using enum MachineInstallOutcome;
using enum MachineRecoveryState;
constexpr wchar_t install_mutex_name[] = L"Global\\DarkHephy.ManagedMachineInstall.v1";

constexpr unsigned component_bit(MachineComponent component)
{
    return 1u << static_cast<unsigned>(component);
}

constexpr unsigned supported_components =
    component_bit(MachineComponent::Msvc) | component_bit(MachineComponent::WindowsSdk) |
    component_bit(MachineComponent::VcRuntime) | component_bit(MachineComponent::NetFxSdk);

environment::Inspection inspect_component(const MachineInstallAction &action, const MachineProbe &probe,
                                          bool exact = false)
{
    auto current = probe(exact ? std::optional{action.install.version} : std::nullopt);
    if (current.required != action.required)
    {
        throw Error(Failure::Conflict, "The machine requirement changed after planning. Rerun doctor");
    }

    return current;
}

void verify_machine_authority()
{
    if (!has_machine_install_authority())
    {
        throw Error(Failure::Denied,
                    "Managed machine installation requires an already elevated administrator worker");
    }
}

std::optional<MachineInstallResult> check_prior_phase(const std::optional<detail::MachineRecovery> &previous,
                                                      unsigned scope)
{
    if (!previous)
    {
        return {};
    }

    if (auto blocked = detail::machine_recovery_gate(*previous, detail::current_machine_boot(), true))
    {
        return blocked;
    }

    if ((previous->components & scope) != previous->components)
    {
        return MachineInstallResult{
            Failed,
            {},
            "Rerun --managed-setup-only with a source workflow that verifies all prerequisites "
            "from the interrupted or incomplete phase",
            {},
            {},
            previous->state};
    }

    return {};
}

void record_install_outcome(const detail::MachineJournalPort &journal, const detail::MachineBoot &boot,
                            unsigned scope, MachineInstallResult &result)
{
    if (result.outcome == Interrupted)
    {
        result.recovery = Installing;
        return;
    }

    if (result.outcome == RestartRequired)
    {
        journal.save({Restart, boot.id, result.exit_code.value(), scope, boot.sequence});
        result.recovery = Restart;
        return;
    }

    const auto state = result.outcome == Cancelled ? CancelledInstall : Partial;
    journal.save({state, boot.id, 0, scope, boot.sequence});
    result.recovery = state;
}

MachineInstallResult launch_registered_install(const MachineInstallAction &action,
                                               const detail::MachineJournalPort &journal, unsigned scope,
                                               bool &has_record, const Cancellation &stop)
{
    MachineInstallResult result{Failed};
    detail::with_installer_scratch(
        action.install.payload.file.parent_path().parent_path(), [&](const fs::path &scratch) {
            const auto boot = detail::current_machine_boot();
            result = detail::run_machine_installer(action.install, scratch, stop, [&] {
                journal.save({Installing, boot.id, 0, scope, boot.sequence});
                has_record = true;
            });
            record_install_outcome(journal, boot, scope, result);
        });
    return result;
}

std::optional<MachineInstallResult> verify_locked_phase(const detail::MachineJournalPort &journal,
                                                        unsigned scope, const MachineInstallWork &work,
                                                        const Cancellation &stop)
{
    const auto previous = journal.read();
    if (auto blocked = check_prior_phase(previous, scope))
    {
        return blocked;
    }

    bool has_record = previous.has_value();
    const auto install = [&](const MachineInstallAction &action, const MachinePolicyReader &policy,
                             const MachineProbe &probe, bool already_launched) -> MachineInstallResult {
        try
        {
            detail::check_cancellation(stop);
            if ((scope & component_bit(action.install.scope.component)) == 0)
            {
                throw Error(Failure::Conflict, "The machine component is outside the verification scope");
            }

            MachineInstallResult result{Failed};
            detail::with_locked_machine_layout(action.install.payload.file, stop, [&] {
                detail::verify_machine_install_inputs(action, policy, stop);
                result = detail::execute_machine_install(
                    action, probe,
                    [&] { return launch_registered_install(action, journal, scope, has_record, stop); }, stop,
                    already_launched);
            });
            return result;
        }
        catch (const Error &error)
        {
            return {error.failure == Failure::Cancelled ? Cancelled : Failed, {}, error.what()};
        }
    };
    if (work(install))
    {
        detail::check_cancellation(stop);
        if (has_record)
        {
            journal.clear();
        }
    }

    return {};
}
} // namespace

MachineInstallResult detail::execute_machine_install(const MachineInstallAction &action,
                                                     const MachineProbe &probe, const MachineLauncher &launch,
                                                     const Cancellation &stop, bool already_launched)
{
    using enum MachineInstallOutcome;
    MachineInstallResult result{Failed};
    try
    {
        detail::check_cancellation(stop);
        const auto current = inspect_component(action, probe, already_launched);
        if (already_launched && (current.state != environment::InspectionState::satisfied ||
                                 current.detected.version != action.install.version))
        {
            throw Error(Failure::Integrity, "The shared installer did not supply this approved component "
                                            "version. " +
                                                current.detected.detail);
        }

        if (current.state == environment::InspectionState::satisfied)
        {
            return {Reused, {}, {}, {}, current.detected};
        }

        if (current.state != environment::InspectionState::missing)
        {
            throw Error(Failure::Conflict,
                        "The machine prerequisite is no longer missing. Correct its state and rerun doctor");
        }

        result = launch();
        if (result.outcome == Installed)
        {
            const auto verified = inspect_component(action, probe, true);
            if (verified.state != environment::InspectionState::satisfied ||
                verified.detected.version != action.install.version)
            {
                throw Error(Failure::Integrity, "Installer reported success but inspection could not verify "
                                                "the approved component version. " +
                                                    verified.detected.detail);
            }

            result.verified = verified.detected;
            result.recovery.reset();
        }

        return result;
    }
    catch (const Error &error)
    {
        result.outcome = error.failure == Failure::Cancelled ? Cancelled : Failed;
        result.reason = error.what();
    }
    catch (const std::exception &error)
    {
        result.outcome = Failed;
        result.reason = error.what();
    }

    return result;
}

void detail::verify_machine_install_inputs(const MachineInstallAction &action,
                                           const MachinePolicyReader &policy, const Cancellation &stop)
{
    const auto &file = action.install.payload.file;
    const auto measured = artifacts::measure(file, [&] { check_cancellation(stop); });
    if (measured.sha256 != action.install.payload.sha256 || file.extension() != L".exe" ||
        !platform::windows_executable(file))
    {
        throw Error(Failure::Integrity, "The approved installer payload changed or is not a compatible .exe");
    }

    const auto &layout_pin = action.install.layout_sha256;
    if (!layout_pin.empty() && machine_layout_identity(file.parent_path(), stop) != layout_pin)
    {
        throw Error(Failure::Integrity, "The approved installer layout SHA-256 changed. Rerun plan");
    }

    const auto approved = select_machine_install(action.install.scope.component, action.required, policy());
    if (const auto *unavailable = std::get_if<Unavailable>(&approved))
    {
        throw Error(unavailable->failure, unavailable->reason);
    }

    if (std::get<MachineInstallAction>(approved) != action)
    {
        throw Error(Failure::Integrity,
                    "The approved recipe, executable identity or arguments changed. Rerun plan");
    }
}

std::optional<MachineInstallResult> machine_recovery_blocker()
{
    std::optional<MachineInstallResult> blocked;
    detail::with_machine_journal(false, [&](const detail::MachineJournalPort &journal) {
        if (const auto record = journal.read())
        {
            blocked = detail::machine_recovery_gate(*record, detail::current_machine_boot(), false);
        }
    });
    return blocked;
}

std::optional<MachineInstallResult> run_machine_install_phase(std::span<const MachineComponent> components,
                                                              const MachineInstallWork &work,
                                                              const Cancellation &stop)
{
    try
    {
        verify_machine_authority();
        std::optional<MachineInstallResult> blocked;
        detail::with_machine_install_lock(install_mutex_name, true, stop, [&] {
            verify_machine_authority();
            unsigned scope = 0;
            for (const auto component : components)
            {
                scope |= component_bit(component);
            }

            detail::with_machine_journal(true, [&](const detail::MachineJournalPort &journal) {
                blocked = verify_locked_phase(journal, scope, work, stop);
            });
        });
        return blocked;
    }
    catch (const Error &error)
    {
        return MachineInstallResult{
            error.failure == Failure::Cancelled ? Cancelled : Failed, {}, error.what()};
    }
    catch (const std::exception &error)
    {
        return MachineInstallResult{Failed, {}, error.what()};
    }
}

Result<detail::MachineRecovery> detail::decode_machine_recovery(std::span<const unsigned long> data)
{
    using enum MachineRecoveryState;
    const bool legacy = data.size() == legacy_recovery_words && data.front() == legacy_recovery_schema;
    const bool current =
        data.size() == MachineRecoveryData{}.size() && data.front() == recovery_schema && data.back() != 0;
    if (!legacy && !current)
    {
        return Result<MachineRecovery>::failure(
            {ErrorCode::DependencyFailure,
             "Managed installation recovery state is invalid. Quarantine and inspect the worker"});
    }

    const auto state = static_cast<MachineRecoveryState>(data[1]);
    const MachineBootId boot{static_cast<unsigned>(data[2]), static_cast<unsigned>(data[3]),
                             static_cast<unsigned>(data[4]), static_cast<unsigned>(data[5])};
    const auto components = static_cast<unsigned>(data[7]);
    constexpr std::array states{Installing, Partial, CancelledInstall, Restart};
    const bool known_state = std::ranges::find(states, state) != states.end();
    if (!known_state || boot == MachineBootId{} ||
        (state == Restart ? !installer_restart_exit(data[6]) : data[6] != 0) || !components ||
        (components & ~supported_components) != 0)
    {
        return Result<MachineRecovery>::failure(
            {ErrorCode::DependencyFailure,
             "Managed installation recovery state is invalid. Quarantine and inspect the worker"});
    }

    return Result<MachineRecovery>::success(
        MachineRecovery{state, boot, data[6], components, legacy ? 0 : data.back()});
}
} // namespace dh::provisioning
