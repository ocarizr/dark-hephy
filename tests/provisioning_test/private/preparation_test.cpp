#include "fixture_process.hpp"
#include "managed_support.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <future>
#include <test_support/result_test/assertions.hpp>
#include <thread>
#include <utility>

namespace tests
{
void wait_for_file(const fs::path &file)
{
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(8);
    while (!fs::exists(file))
    {
        Assert::IsTrue(std::chrono::steady_clock::now() < until,
                       L"Installer never reached its paused fixture");
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

namespace
{
struct ManagedProcessFixture
{
    const Worker worker;
    const fs::path program = fixture_binary("provisioning_worker_fixture.exe");
    const fs::path payload = fixture_binary();

    Child launch(std::wstring_view label, std::wstring_view mode = L"success") const
    {
        return Child(program, L"\"" + program.wstring() + L"\" --managed-worker \"" +
                                  worker.directory.wstring() + L"\" \"" + payload.wstring() + L"\" " +
                                  std::wstring(label) + L" " + std::wstring(mode));
    }

    std::vector<std::string> launches() const
    {
        std::ifstream log(worker.directory / "launches");
        std::vector<std::string> entries;
        std::string entry;
        while (std::getline(log, entry))
        {
            entries.push_back(entry);
        }

        return entries;
    }
};

// Win32 exit statuses observed from the controlled native fixture.
constexpr unsigned long installer_success = 0;
constexpr unsigned long installer_restart_required = 3010;
constexpr unsigned long installer_restart_initiated = 1641;
constexpr unsigned long unknown_installer_exit = 31;
constexpr unsigned long fixture_installed = 10;
constexpr unsigned long fixture_reused = 11;
constexpr unsigned long fixture_cancelled = 12;
constexpr unsigned long fixture_failed = 13;

} // namespace

TEST_CLASS(ProvisioningTests)
{
  public:
    TEST_METHOD(ManagedArchiveUnreadableInputHasTypedFailure)
    {
        const auto invalid = prep::detail::scan_archive(std::filesystem::path(__FILE__) / "invalid.tar");
        Assert::IsTrue(invalid.error_if() && invalid.error_if()->code == dh::ErrorCode::IoFailure);
    }

    TEST_METHOD(ManagedRetryReusesVerifiedPartialProgressWithoutAnInstallerSuccessMarker)
    {
        const ManagedProcessFixture fixture;
        Assert::AreEqual(fixture_failed, fixture.launch(L"owner", L"fail").status());
        Assert::AreEqual(fixture_reused, fixture.launch(L"reconcile").status());

        fs::remove(fixture.worker.target / "include/fixture.h");
        fs::remove(fixture.worker.target / "version.txt");
        Assert::AreEqual(fixture_installed, fixture.launch(L"repair").status());
        Assert::IsTrue(fixture.launches() == (std::vector<std::string>{"owner", "repair"}));
    }

    TEST_METHOD(ManagedRecoveryDecodesOnlyKnownStatesAndUsesTheWindowsBootIdentity)
    {
        const std::array<unsigned long, 8> valid{1, 4, 1, 2, 3, 4, installer_restart_required, 2};
        const auto decoded = prep::detail::decode_machine_recovery(valid);
        Assert::IsTrue(decoded.value_if() != nullptr);
        const auto &record = *decoded.value_if();
        Assert::IsTrue(record.state == prep::MachineRecoveryState::Restart);
        Assert::AreEqual(static_cast<unsigned long>(installer_restart_required), record.restart_code);

        for (const auto corrupt_word : {0u, 1u, 6u, 7u})
        {
            auto corrupt = valid;
            corrupt[corrupt_word] = 99;
            const auto rejected = prep::detail::decode_machine_recovery(corrupt);
            Assert::IsTrue(rejected.error_if() &&
                           rejected.error_if()->code == dh::ErrorCode::DependencyFailure);
        }

        const auto current = dh::testing::expect_value(prep::detail::current_machine_boot());
        Assert::IsFalse(current.id == prep::detail::MachineBootId{});
        Assert::IsTrue(current.id == dh::testing::expect_value(prep::detail::current_machine_boot()).id);
        Assert::IsTrue(current.sequence > 0);
        Assert::AreEqual(current.sequence,
                         dh::testing::expect_value(prep::detail::current_machine_boot()).sequence);
    }

    TEST_METHOD(ManagedInstallerReceivesWindowsAndProfileFolders)
    {
        const Worker worker;
        const ManagedFixture installer(fixture_binary(), worker.target, "windows-folders");
        const auto result = installer.execute();
        const auto diagnostic = result.reason + " (exit " +
                                std::to_string(result.exit_code.value_or(unknown_installer_exit)) + ") " +
                                result.diagnostics;
        const std::wstring message(diagnostic.begin(), diagnostic.end());
        Assert::IsTrue(result.outcome == prep::MachineInstallOutcome::Installed, message.c_str());
    }

    TEST_METHOD(ManagedRecoveryDecodesTheWindowsBootSequence)
    {
        using enum prep::MachineInstallOutcome;
        constexpr auto sdk_scope = (1UL << static_cast<unsigned>(prep::MachineComponent::WindowsSdk)) |
                                   (1UL << static_cast<unsigned>(prep::MachineComponent::NetFxSdk));
        const prep::detail::MachineRecoveryData valid{2,         4, 1, 2, 3, 4, installer_restart_required,
                                                      sdk_scope, 41};
        const auto decoded = prep::detail::decode_machine_recovery(valid);
        Assert::IsTrue(decoded.value_if() != nullptr);
        const auto &record = *decoded.value_if();
        Assert::IsTrue(record.state == prep::MachineRecoveryState::Restart);
        Assert::AreEqual(41ul, record.boot_sequence);

        const auto blocked = [&](unsigned long sequence, bool full, bool administrator) {
            return prep::detail::machine_recovery_gate(record, {record.boot, sequence, full}, administrator);
        };
        for (const auto sequence : {40ul, 41ul})
        {
            const auto result = blocked(sequence, true, true);
            Assert::IsTrue(result && result->outcome == RestartRequired);
        }

        const auto hybrid = blocked(42, false, true);
        Assert::IsTrue(hybrid && hybrid->outcome == RestartRequired);
        const auto standard = blocked(42, true, false);
        Assert::IsTrue(standard && standard->outcome == Failed);
        Assert::IsFalse(blocked(42, true, true).has_value());

        auto invalid = valid;
        invalid.back() = 0;
        const auto invalid_boot = prep::detail::decode_machine_recovery(invalid);
        Assert::IsTrue(invalid_boot.error_if() &&
                       invalid_boot.error_if()->code == dh::ErrorCode::DependencyFailure);
        const auto truncated = prep::detail::decode_machine_recovery(std::span(valid).first(8));
        Assert::IsTrue(truncated.error_if() &&
                       truncated.error_if()->code == dh::ErrorCode::DependencyFailure);
    }

    TEST_METHOD(ManagedRecoveryRequiresADifferentBootAndAnAdministratorReprobe)
    {
        using enum prep::MachineInstallOutcome;
        using enum prep::MachineRecoveryState;
        constexpr prep::detail::MachineBootId before{1, 2, 3, 4};
        constexpr prep::detail::MachineBootId after{1, 2, 3, 5};
        const auto gate = [](auto state, auto previous, auto current, bool machine_phase) {
            return prep::detail::machine_recovery_gate({state, previous}, {current, 1, true}, machine_phase);
        };

        for (const auto state : {Installing, Restart})
        {
            for (const auto machine_phase : {true, false})
            {
                const auto same = gate(state, before, before, machine_phase);
                const auto expected = machine_phase || state == Restart ? RestartRequired : Failed;
                Assert::IsTrue(same && same->outcome == expected);
            }

            Assert::IsFalse(gate(state, before, after, true).has_value());
            const auto hybrid = prep::detail::machine_recovery_gate({state, before}, {after, 1, false}, true);
            Assert::IsTrue(hybrid && hybrid->outcome == RestartRequired);
            const auto standard = gate(state, before, after, false);
            Assert::IsTrue(standard && standard->outcome == Failed);
        }

        for (const auto state : {Partial, CancelledInstall})
        {
            Assert::IsFalse(gate(state, before, before, true).has_value());
            const auto standard = gate(state, before, before, false);
            Assert::IsTrue(standard && standard->outcome == Failed);
        }
    }

    TEST_METHOD(ManagedInstallRequiresObservedSuccessAndReportsFailedOrRestartingExitCodes)
    {
        using enum prep::MachineInstallOutcome;
        const auto verify = [&](std::string mode, unsigned long exit, prep::MachineInstallOutcome outcome) {
            const Worker worker;
            const ManagedFixture installer(fixture_binary(), worker.target, std::move(mode));
            const auto result = installer.execute();
            Assert::IsTrue(result.exit_code == exit);
            Assert::IsTrue(result.outcome == outcome);
            Assert::IsFalse(result.reason.empty());
        };
        verify("missing", installer_success, Failed);
        verify("fail", 23, Failed);
        verify("restart", installer_restart_required, RestartRequired);
        verify("reboot_started", installer_restart_initiated, RestartRequired);
    }

    TEST_METHOD(NetFxInstallPolicyRequiresThePinnedPackInvocationAndMatchingGrant)
    {
        const auto component = prep::MachineComponent::NetFxSdk;
        const auto scope = prep::MachineInstallScope{prep::managed_install_revision,
                                                     prep::MachinePlatform::Win64, component};
        constexpr auto name = "ue59-netfx_sdk";
        prep::MachineInstallPolicy policy;
        const prep::MachineInstallRecipe approved{
            scope,
            prep::netfx_developer_pack_version,
            {fixture_binary(), std::string(prep::netfx_developer_pack_sha256)},
            {"/install", "/quiet", "/norestart"}};
        auto &recipe = policy.recipes.emplace(name, approved).first->second;
        const auto compatible = env::VersionConstraint::at_least(env::Version{4, 6});
        const auto preview = [&] { return prep::preview_machine_install(component, compatible, policy); };
        Assert::IsTrue(std::get<prep::Unavailable>(preview()).failure == prep::Failure::Denied);
        policy.grants.emplace(name, managed_scope);
        Assert::IsTrue(std::get<prep::Unavailable>(preview()).failure == prep::Failure::Denied);
        policy.grants.at(name) = scope;
        Assert::IsTrue(std::get<prep::Unavailable>(preview()).failure == prep::Failure::Integrity);
        for (const auto &change : {env::Version{4, 8, 1}, env::Version{4, 6, 2}})
        {
            recipe.version = change;
            Assert::IsTrue(std::get<prep::Unavailable>(preview()).reason.find("Developer Pack pin") !=
                           std::string::npos);
        }

        recipe = approved;
        recipe.arguments.pop_back();
        Assert::IsTrue(std::get<prep::Unavailable>(preview()).failure == prep::Failure::Unavailable);
        recipe = approved;
        recipe.payload.sha256 = dh::testing::expect_value(dh::artifacts::measure(recipe.payload.file)).sha256;
        Assert::IsTrue(std::get<prep::Unavailable>(preview()).failure == prep::Failure::Unavailable);
    }

    TEST_METHOD(NetFxInstallerSuccessRequiresTheSelectedPinAndRetryReusesUsableSdk)
    {
        using enum prep::MachineInstallOutcome;
        const auto pinned = prep::netfx_developer_pack_version;
        const auto required = env::VersionConstraint::at_least(env::Version{4, 6});
        const prep::MachineInstallAction action{
            "ue59-netfx_sdk",
            {{prep::managed_install_revision, prep::MachinePlatform::Win64, prep::MachineComponent::NetFxSdk},
             pinned,
             {},
             {}},
            required};
        std::optional<env::Version> detected;
        unsigned attempts = 0;
        unsigned exact_probes = 0;
        const auto execute = [&](env::Version exposed) {
            return prep::detail::execute_machine_install(
                action,
                [&](auto exact) {
                    if (exact)
                    {
                        Assert::IsTrue(exact == pinned);
                        ++exact_probes;
                    }

                    return dh::Result<env::Inspection>::success(env::inspect(
                        required, {detected ? env::ObservationState::present : env::ObservationState::missing,
                                   detected,
                                   {}}));
                },
                [&] {
                    ++attempts;
                    detected = exposed;
                    return prep::MachineInstallResult{Installed, 0UL};
                },
                {});
        };
        const auto failed = execute({4, 6, 2});
        Assert::IsTrue(failed.outcome == Failed && failed.reason.find("verify") != std::string::npos);
        Assert::IsTrue(execute(pinned).outcome == Reused);
        Assert::AreEqual(1u, attempts);
        detected.reset();
        const auto verified = execute(pinned);
        Assert::IsTrue(verified.outcome == Installed && verified.verified &&
                       verified.verified->version == pinned);
        Assert::IsTrue(execute(pinned).outcome == Reused);
        Assert::AreEqual(2u, attempts);
        Assert::AreEqual(2u, exact_probes);
    }

    TEST_METHOD(ManagedWorkersWaitAcrossProcessesAndOneReusesTheVerifiedInstall)
    {
        const ManagedProcessFixture fixture;
        const auto installer = fixture.launch(L"owner", L"gated");
        wait_for_file(fixture.worker.target / "child-started");

        const auto contender = fixture.launch(L"observer");
        wait_for_file(fixture.worker.directory / "observer-waiting");
        const auto cancelled = fixture.launch(L"cancelled");
        wait_for_file(fixture.worker.directory / "cancelled-waiting");
        write(fixture.worker.directory / "cancelled-cancel", "");
        Assert::AreEqual(fixture_cancelled, cancelled.status());
        const auto revoked = fixture.launch(L"revoked");
        wait_for_file(fixture.worker.directory / "revoked-waiting");
        write(fixture.worker.directory / "revoked-revoke", "");
        Assert::IsTrue(fixture.launches() == std::vector<std::string>{"owner"});

        write(fixture.worker.target / "allow-finish", "");
        Assert::AreEqual(fixture_installed, installer.status());
        Assert::AreEqual(fixture_reused, contender.status());
        Assert::AreEqual(fixture_failed, revoked.status());
        Assert::IsTrue(fixture.launches() == std::vector<std::string>{"owner"});
    }

    TEST_METHOD(ManagedWorkerDeathKillsTheInstallerChildAndReleasesTheLock)
    {
        const ManagedProcessFixture fixture;
        const auto owner = fixture.launch(L"owner", L"gated");
        const auto pid_file = fixture.worker.target / "child-started";
        wait_for_file(pid_file);
        unsigned long pid{};
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (!pid)
        {
            std::ifstream(pid_file) >> pid;
            Assert::IsTrue(std::chrono::steady_clock::now() < deadline);
            std::this_thread::yield();
        }

        const ObservedFixtureProcess child(pid);
        const auto recovering = fixture.launch(L"recovering");
        wait_for_file(fixture.worker.directory / "recovering-waiting");
        owner.abort();
        child.wait_for_exit();
        Assert::AreEqual(fixture_installed, recovering.status());
        Assert::IsTrue(fixture.launches() == (std::vector<std::string>{"owner", "recovering"}));
    }

    TEST_METHOD(ManagedAuthorityBoundaryUsesTheActualWorkerToken)
    {
        using enum prep::MachineInstallOutcome;
        const Worker worker;
        if (dh::testing::expect_value(prep::has_machine_install_authority()))
        {
            Assert::Fail(
                L"[DarkHephy qualification skipped] This denial case requires a standard Windows worker.");
        }

        const auto unprotected_profile = worker.source / "profile.json";
        write(unprotected_profile, R"({"schema":1})");
        fails_with(prep::Failure::Denied, prep::read_machine_install_profile(unprotected_profile));
        const ManagedFixture installer(fixture_binary(), worker.target, "success");
        bool entered = false;
        const auto result = prep::run_machine_install_phase({}, [&](const auto &) {
            entered = true;
            return dh::Result<bool>::success(false);
        });
        Assert::IsFalse(entered);
        Assert::IsTrue(result && result->outcome == Failed &&
                       result->reason.find("administrator") != std::string::npos);
        Assert::IsTrue(fs::is_empty(worker.target));
    }

    TEST_METHOD(ManagedAuthorityInstallsOnlyWithAProtectedFixture)
    {
        using enum prep::MachineInstallOutcome;
        const Worker worker;
        const auto *protected_fixture = _wgetenv(L"DARKHEPHY_MANAGED_TEST_FIXTURE");
        if (!protected_fixture || !*protected_fixture)
        {
            if (_wgetenv(L"DARKHEPHY_QUALIFY_MANAGED_INSTALLER"))
            {
                Assert::Fail(L"Blocked: Set DARKHEPHY_MANAGED_TEST_FIXTURE on a disposable elevated worker.");
            }

            Assert::Fail(L"[DarkHephy qualification skipped] Set DARKHEPHY_MANAGED_TEST_FIXTURE on a "
                         L"disposable elevated worker.");
        }

        Assert::IsTrue(dh::testing::expect_value(prep::has_machine_install_authority()),
                       L"Blocked: managed installer qualification requires an elevated worker.");
        const fs::path payload(protected_fixture);
        Assert::IsTrue(fs::is_regular_file(payload), L"Blocked: managed installer fixture is missing.");
        Assert::IsTrue(dh::testing::expect_value(dh::artifacts::measure(payload)).sha256 ==
                       dh::testing::expect_value(dh::artifacts::measure(fixture_binary())).sha256);
        const ManagedFixture installer(payload, worker.target, "success");
        const std::array components{managed_scope.component};
        const auto blocked =
            prep::run_machine_install_phase(components, [&](const prep::MachineInstall &install) {
                const auto result = install(
                    installer.action,
                    [&] { return dh::Result<prep::MachineInstallPolicy>::success(installer.policy); },
                    [&](auto) { return dh::Result<env::Inspection>::success(installer.probe()); }, false);
                Assert::IsTrue(result.outcome == Installed, dh::from_utf8(result.reason).c_str());
                Assert::IsTrue(installer.probe().state == env::InspectionState::satisfied);
                return dh::Result<bool>::success(true);
            });
        Assert::IsFalse(blocked.has_value(), blocked ? dh::from_utf8(blocked->reason).c_str() : L"");
    }

    TEST_METHOD(ManagedRestartRecordSurvivesAnEarlyRerunOnAnOptInDisposableWorker)
    {
        using enum prep::MachineInstallOutcome;
        const auto *protected_fixture = _wgetenv(L"DARKHEPHY_MANAGED_TEST_FIXTURE");
        if (!protected_fixture || !*protected_fixture)
        {
            if (_wgetenv(L"DARKHEPHY_QUALIFY_MANAGED_INSTALLER"))
            {
                Assert::Fail(L"Blocked: Set DARKHEPHY_MANAGED_TEST_FIXTURE on a disposable elevated worker.");
            }

            Assert::Fail(L"[DarkHephy qualification skipped] Set DARKHEPHY_MANAGED_TEST_FIXTURE on a "
                         L"disposable elevated worker.");
        }

        Assert::IsTrue(dh::testing::expect_value(prep::has_machine_install_authority()),
                       L"Blocked: managed installer qualification requires an elevated worker.");

        const fs::path payload(protected_fixture);
        Assert::IsTrue(fs::is_regular_file(payload), L"Blocked: managed installer fixture is missing.");
        Assert::IsTrue(dh::testing::expect_value(dh::artifacts::measure(payload)).sha256 ==
                       dh::testing::expect_value(dh::artifacts::measure(fixture_binary())).sha256);
        Assert::IsFalse(dh::testing::expect_value(prep::machine_recovery_blocker()).has_value(),
                        L"Use a clean disposable worker");
        const auto boot = dh::testing::expect_value(prep::detail::current_machine_boot());
        Assert::IsTrue(boot.full && boot.sequence > 1, L"Start the disposable guest with Restart");

        const Worker worker;
        const ManagedFixture fixture(payload, worker.target, "restart");
        const std::array components{managed_scope.component};
        const auto install_fixture = [&](const prep::MachineInstall &install) {
            return install(
                fixture.action,
                [&] { return dh::Result<prep::MachineInstallPolicy>::success(fixture.policy); },
                [&](auto) { return dh::Result<env::Inspection>::success(fixture.probe()); }, false);
        };
        const auto launch = prep::run_machine_install_phase(components, [&](const auto &install) {
            Assert::IsTrue(install_fixture(install).outcome == RestartRequired);
            return dh::Result<bool>::success(false);
        });
        Assert::IsFalse(launch.has_value(), launch ? dh::from_utf8(launch->reason).c_str() : L"");
        Assert::IsTrue(fixture.probe().state == env::InspectionState::satisfied);
        bool entered = false;
        const auto early = prep::run_machine_install_phase(components, [&](const auto &) {
            entered = true;
            return dh::Result<bool>::success(false);
        });
        Assert::IsFalse(entered);
        Assert::IsTrue(early && early->outcome == RestartRequired);
        const auto standard = dh::testing::expect_value(prep::machine_recovery_blocker());
        Assert::IsTrue(standard && standard->outcome == RestartRequired);

        // Decrement the fixture's saved boot sequence to simulate a reboot.
        simulate_recovery_after_restart(boot.sequence);

        const auto post_boot = dh::testing::expect_value(prep::machine_recovery_blocker());
        Assert::IsTrue(post_boot && post_boot->outcome == Failed);
        const std::array unrelated{prep::MachineComponent::VcRuntime};
        const auto wrong_scope = prep::run_machine_install_phase(
            unrelated, [](const auto &) { return dh::Result<bool>::success(false); });
        Assert::IsTrue(wrong_scope && wrong_scope->outcome == Failed);
        const auto recovered = prep::run_machine_install_phase(components, [&](const auto &install) {
            Assert::IsTrue(install_fixture(install).outcome == Reused);
            return dh::Result<bool>::success(fixture.probe().state == env::InspectionState::satisfied);
        });
        Assert::IsFalse(recovered.has_value(), recovered ? dh::from_utf8(recovered->reason).c_str() : L"");
        Assert::IsFalse(dh::testing::expect_value(prep::machine_recovery_blocker()).has_value());
    }

    TEST_METHOD(IndependentProcessContentionAndAbruptExitRecoverSafely)
    {
        require_standard_installer_worker();

        const Worker worker;
        const auto program = fixture_binary("provisioning_worker_fixture.exe");
        const auto path = worker.source / "test installer.exe";
        fs::copy_file(fixture_binary(), path);
        const auto grants = pinned_installer(path);
        const auto action = worker.preview(grants);
        write(worker.directory / "hold-installer", "");
        {
            const Child interrupted(program, L"\"" + program.wstring() + L"\" --prepare-worker \"" +
                                                 worker.target.wstring() + L"\" \"" + path.wstring() + L"\"");
            wait_for_file(workspace(action) / "io/installation/include/fixture.h");
            std::promise<prep::Failure> result;
            auto cancelled = result.get_future();
            std::jthread contender([&](std::stop_token stop) {
                const auto outcome =
                    prep::prepare(action, worker.target, grants, [stop] { return stop.stop_requested(); });
                if (const auto *error = outcome.error_if())
                {
                    result.set_value(prep::preparation_failure(error->code));
                }
                else
                {
                    result.set_exception(
                        std::make_exception_ptr(std::logic_error("Contender unexpectedly succeeded")));
                }
            });
            Assert::IsTrue(cancelled.wait_for(std::chrono::milliseconds(150)) == std::future_status::timeout);
            contender.request_stop();
            contender.join();
            Assert::IsTrue(cancelled.get() == prep::Failure::Cancelled);
            Assert::IsFalse(fs::exists(action.destination));
        }

        fs::remove(worker.directory / "hold-installer");
        Assert::IsTrue(completed(prep::prepare(action, worker.target, grants), prep::Outcome::Installed));
        Assert::IsTrue(completed(prep::prepare(action, worker.target, grants), prep::Outcome::Reused));
        Assert::IsFalse(fs::exists(workspace(action)));
    }
};
} // namespace tests
