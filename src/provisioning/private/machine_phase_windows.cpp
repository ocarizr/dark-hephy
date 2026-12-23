#include "setup_internals.hpp"
#include <algorithm>
#include <artifacts/publication_compatibility.hpp>
#include <platform_contracts/effects.hpp>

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

MachineInstallResult failed(dh::Error error)
{
    return {error.code == ErrorCode::Cancelled ? Cancelled : Failed, {}, std::move(error.message)};
}

// CPP-12 composition supplies source inspection, profile parsing, and reporting callbacks.
template <typename Callback>
Result<std::invoke_result_t<Callback>> invoke_machine_boundary(Callback &&callback)
{
    using Value = std::invoke_result_t<Callback>;
    try
    {
        return Result<Value>::success(std::forward<Callback>(callback)());
    }
    catch (const std::runtime_error &error)
    {
        return Result<Value>::failure({ErrorCode::Unavailable, error.what()});
    }
    catch (const std::logic_error &error)
    {
        return Result<Value>::failure({ErrorCode::InvalidState, error.what()});
    }
}

Result<environment::Inspection> inspect_component(const MachineInstallAction &action,
                                                  const MachineProbe &probe, bool exact)
{
    auto current = invoke_machine_boundary(
        [&] { return probe(exact ? std::optional{action.install.version} : std::nullopt); });
    if (const auto *inspection = current.value_if(); inspection && inspection->required != action.required)
    {
        return Result<environment::Inspection>::failure(
            {ErrorCode::InvalidState, "The machine requirement changed after planning. Rerun doctor"});
    }

    return current;
}

Result<void> verify_machine_authority()
{
    auto authorized_result = has_machine_install_authority();
    if (auto *error = authorized_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &authorized = *authorized_result.value_if();

    if (!authorized)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput,
             "Managed machine installation requires an already elevated administrator worker"});
    }

    return Result<void>::success();
}

Result<std::optional<MachineInstallResult>> check_prior_phase(
    const std::optional<detail::MachineRecovery> &previous, unsigned scope)
{
    if (!previous)
    {
        return Result<std::optional<MachineInstallResult>>::success();
    }

    auto boot_result = detail::current_machine_boot();
    if (auto *error = boot_result.error_if())
    {
        return Result<std::optional<MachineInstallResult>>::failure(std::move(*error));
    }

    const auto &boot = *boot_result.value_if();

    if (auto blocked = detail::machine_recovery_gate(*previous, boot, true))
    {
        return Result<std::optional<MachineInstallResult>>::success(std::move(blocked));
    }

    if ((previous->components & scope) != previous->components)
    {
        return Result<std::optional<MachineInstallResult>>::success(MachineInstallResult{
            Failed,
            {},
            "Rerun --managed-setup-only with a source workflow that verifies all prerequisites "
            "from the interrupted or incomplete phase",
            {},
            {},
            previous->state});
    }

    return Result<std::optional<MachineInstallResult>>::success();
}

Result<void> record_install_outcome(const detail::MachineJournalPort &journal,
                                    const detail::MachineBoot &boot, unsigned scope,
                                    MachineInstallResult &result)
{
    if (result.outcome == Interrupted)
    {
        result.recovery = Installing;
        return Result<void>::success();
    }

    const auto state = result.outcome == RestartRequired ? Restart
                       : result.outcome == Cancelled     ? CancelledInstall
                                                         : Partial;
    const auto restart_code = state == Restart ? result.exit_code.value_or(0) : 0;
    if (state == Restart && !detail::installer_restart_exit(restart_code))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidState, "Cannot record an installer restart without its Windows exit code"});
    }

    auto saved_result = journal.save({state, boot.id, restart_code, scope, boot.sequence});
    if (auto *error = saved_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    result.recovery = state;
    return Result<void>::success();
}

MachineInstallResult launch_registered_install(const MachineInstallAction &action,
                                               const detail::MachineJournalPort &journal, unsigned scope,
                                               bool &has_record, const Cancellation &stop)
{
    MachineInstallResult result{Failed};
    const auto scratch = detail::with_installer_scratch(
        action.install.payload.file.parent_path().parent_path(),
        [&](const fs::path &directory) -> Result<void> {
            auto boot_result = detail::current_machine_boot();
            if (auto *error = boot_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            const auto &boot = *boot_result.value_if();
            auto launched_result =
                detail::run_machine_installer(action.install, directory, stop, [&]() -> Result<void> {
                    auto saved = journal.save({Installing, boot.id, 0, scope, boot.sequence});
                    has_record |= saved.has_value();
                    return saved;
                });
            if (auto *error = launched_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            result = std::move(*launched_result.value_if());
            return record_install_outcome(journal, boot, scope, result);
        });
    if (const auto *error = scratch.error_if())
    {
        result.outcome = error->code == ErrorCode::Cancelled ? Cancelled : Failed;
        result.reason = error->message;
        if (has_record && !result.recovery)
        {
            result.recovery = Installing;
        }
    }

    return result;
}

MachineInstallResult run_locked_install(const MachineInstallAction &action, const MachinePolicyReader &policy,
                                        const MachineProbe &probe, bool already_launched,
                                        const detail::MachineJournalPort &journal, unsigned scope,
                                        bool &has_record, const Cancellation &stop)
{
    if (auto active = detail::check_cancellation(stop); !active)
    {
        return failed(std::move(*active.error_if()));
    }

    if ((scope & component_bit(action.install.scope.component)) == 0)
    {
        return failed({ErrorCode::InvalidState, "The machine component is outside the verification scope"});
    }

    MachineInstallResult result{Failed};
    auto locked =
        detail::with_locked_machine_layout(action.install.payload.file, stop, [&]() -> Result<void> {
            auto approved_result = detail::verify_machine_install_inputs(action, policy, stop);
            if (auto *error = approved_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            result = detail::execute_machine_install(
                action, probe,
                [&] { return launch_registered_install(action, journal, scope, has_record, stop); }, stop,
                already_launched);
            return Result<void>::success();
        });

    return locked ? std::move(result) : failed(std::move(*locked.error_if()));
}

Result<std::optional<MachineInstallResult>> verify_locked_phase(const detail::MachineJournalPort &journal,
                                                                unsigned scope,
                                                                const MachineInstallWork &work,
                                                                const Cancellation &stop)
{
    auto previous_result = journal.read();
    if (auto *error = previous_result.error_if())
    {
        return Result<std::optional<MachineInstallResult>>::failure(std::move(*error));
    }

    const auto &previous = *previous_result.value_if();

    auto blocked = check_prior_phase(previous, scope);
    if (!blocked || blocked.value_if()->has_value())
    {
        return blocked;
    }

    bool has_record = previous.has_value();
    const auto install = [&](const MachineInstallAction &action, const MachinePolicyReader &policy,
                             const MachineProbe &probe, bool already_launched) {
        return run_locked_install(action, policy, probe, already_launched, journal, scope, has_record, stop);
    };
    auto verified_result = invoke_machine_boundary([&] { return work(install); });
    if (auto *error = verified_result.error_if())
    {
        return Result<std::optional<MachineInstallResult>>::failure(std::move(*error));
    }

    const auto &verified = *verified_result.value_if();

    if (verified)
    {
        auto active_result = detail::check_cancellation(stop);
        if (auto *error = active_result.error_if())
        {
            return Result<std::optional<MachineInstallResult>>::failure(std::move(*error));
        }

        if (has_record)
        {
            auto cleared_result = journal.clear();
            if (auto *error = cleared_result.error_if())
            {
                return Result<std::optional<MachineInstallResult>>::failure(std::move(*error));
            }
        }
    }

    return Result<std::optional<MachineInstallResult>>::success();
}

} // namespace

MachineInstallResult detail::execute_machine_install(const MachineInstallAction &action,
                                                     const MachineProbe &probe, const MachineLauncher &launch,
                                                     const Cancellation &stop, bool already_launched)
{
    if (auto active = detail::check_cancellation(stop); !active)
    {
        return failed(std::move(*active.error_if()));
    }

    auto inspected = inspect_component(action, probe, already_launched);
    if (auto *error = inspected.error_if())
    {
        return failed(std::move(*error));
    }

    const auto &current = *inspected.value_if();
    if (already_launched && (current.state != environment::InspectionState::satisfied ||
                             current.detected.version != action.install.version))
    {
        return failed(
            {ErrorCode::DependencyFailure, "The shared installer did not supply this approved component "
                                           "version. " +
                                               current.detected.detail});
    }

    if (current.state == environment::InspectionState::satisfied)
    {
        return {Reused, {}, {}, {}, current.detected};
    }

    if (current.state != environment::InspectionState::missing)
    {
        return failed({ErrorCode::InvalidState,
                       "The machine prerequisite is no longer missing. Correct its state and rerun doctor"});
    }

    auto result = launch();
    if (result.outcome != Installed)
    {
        return result;
    }

    auto verification = inspect_component(action, probe, true);
    if (auto *error = verification.error_if())
    {
        result.outcome = Failed;
        result.reason = std::move(error->message);
        return result;
    }

    const auto &verified = *verification.value_if();
    if (verified.state != environment::InspectionState::satisfied ||
        verified.detected.version != action.install.version)
    {
        result.outcome = Failed;
        result.reason =
            "Installer reported success but inspection could not verify the approved component version. " +
            verified.detected.detail;
        return result;
    }

    result.verified = verified.detected;
    result.recovery.reset();
    return result;
}

Result<void> detail::verify_machine_install_inputs(const MachineInstallAction &action,
                                                   const MachinePolicyReader &policy,
                                                   const Cancellation &stop)
{
    const auto &file = action.install.payload.file;
    auto measured_result = verified_file(file, stop);
    if (auto *error = measured_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &measured = *measured_result.value_if();

    if (measured.sha256 != action.install.payload.sha256 || file.extension() != L".exe" ||
        !platform::windows_executable(file))
    {
        return Result<void>::failure({ErrorCode::DependencyFailure,
                                      "The approved installer payload changed or is not a compatible .exe"});
    }

    const auto &layout_pin = action.install.layout_sha256;
    if (!layout_pin.empty())
    {
        auto layout_result = machine_layout_identity(file.parent_path(), stop);
        if (auto *error = layout_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &layout = *layout_result.value_if();

        if (layout != layout_pin)
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure, "The approved installer layout SHA-256 changed. Rerun plan"});
        }
    }

    auto current_result = invoke_machine_boundary(policy);
    if (auto *error = current_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &current = *current_result.value_if();

    const auto approved = select_machine_install(action.install.scope.component, action.required, current);
    if (const auto *unavailable = std::get_if<Unavailable>(&approved))
    {
        return Result<void>::failure({error_code(unavailable->failure), unavailable->reason});
    }

    if (std::get<MachineInstallAction>(approved) != action)
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure,
             "The approved recipe, executable identity or arguments changed. Rerun plan"});
    }

    return Result<void>::success();
}

Result<std::optional<MachineInstallResult>> machine_recovery_blocker()
{
    std::optional<MachineInstallResult> blocked;
    auto read =
        detail::with_machine_journal(false, [&](const detail::MachineJournalPort &journal) -> Result<void> {
            auto record_result = journal.read();
            if (auto *error = record_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            const auto &record = *record_result.value_if();

            if (record)
            {
                auto boot_result = detail::current_machine_boot();
                if (auto *error = boot_result.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }

                const auto &boot = *boot_result.value_if();

                blocked = detail::machine_recovery_gate(*record, boot, false);
            }

            return Result<void>::success();
        });
    if (auto *error = read.error_if())
    {
        return Result<std::optional<MachineInstallResult>>::failure(std::move(*error));
    }

    return Result<std::optional<MachineInstallResult>>::success(std::move(blocked));
}

std::optional<MachineInstallResult> run_machine_install_phase(std::span<const MachineComponent> components,
                                                              const MachineInstallWork &work,
                                                              const Cancellation &stop)
{
    if (auto authority = verify_machine_authority(); !authority)
    {
        return failed(std::move(*authority.error_if()));
    }

    unsigned scope = 0;
    for (const auto component : components)
    {
        scope |= component_bit(component);
    }

    std::optional<MachineInstallResult> blocked;
    auto locked = detail::with_machine_install_lock(install_mutex_name, true, stop, [&]() -> Result<void> {
        auto authority_result = verify_machine_authority();
        if (auto *error = authority_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return detail::with_machine_journal(
            true, [&](const detail::MachineJournalPort &journal) -> Result<void> {
                auto checked_result = verify_locked_phase(journal, scope, work, stop);
                if (auto *error = checked_result.error_if())
                {
                    return Result<void>::failure(std::move(*error));
                }

                blocked = std::move(*checked_result.value_if());
                return Result<void>::success();
            });
    });
    if (auto *error = locked.error_if())
    {
        return failed(std::move(*error));
    }

    return blocked;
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
