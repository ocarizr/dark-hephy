#define NOMINMAX
#include "provisioning_managed_support.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <future>
#include <thread>
#include <utility>
#include <windows.h>

namespace tests
{
fs::path fixture_binary(const fs::path &filename)
{
    static int module_anchor;
    HMODULE module{};
    Assert::IsTrue(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                          GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                      reinterpret_cast<LPCWSTR>(&module_anchor), &module) != 0);
    wchar_t path[MAX_PATH]{};
    const auto size = GetModuleFileNameW(module, path, MAX_PATH);
    Assert::IsTrue(size > 0 && size < MAX_PATH);
    return fs::path(path).parent_path() / filename;
}

void require_standard_installer_worker()
{
    HANDLE token{};
    Assert::IsTrue(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token) != 0);
    TOKEN_ELEVATION elevation{};
    DWORD size{};
    const auto queried = GetTokenInformation(token, TokenElevation, &elevation, sizeof elevation, &size);
    CloseHandle(token);
    Assert::IsTrue(queried != 0);
    if (elevation.TokenIsElevated)
    {
        if (_wgetenv(L"DARKHEPHY_QUALIFY_INSTALLER"))
        {
            Assert::Fail(L"Blocked: installer execution fixture requires a non-elevated Windows worker.");
        }

        Assert::Fail(L"[DarkHephy qualification skipped] installer execution fixture requires a non-elevated "
                     L"Windows worker.");
    }
}

namespace
{
struct Child
{
    PROCESS_INFORMATION process{};

    Child(const fs::path &program, std::wstring command)
    {
        STARTUPINFOW startup{};
        startup.cb = sizeof startup;
        Assert::IsTrue(CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE,
                                      CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process) != 0);
    }

    DWORD status() const
    {
        Assert::AreEqual(static_cast<DWORD>(WAIT_OBJECT_0), WaitForSingleObject(process.hProcess, 12'000));
        DWORD code{};
        Assert::IsTrue(GetExitCodeProcess(process.hProcess, &code) != 0);
        return code;
    }

    ~Child()
    {
        TerminateProcess(process.hProcess, 1);
        WaitForSingleObject(process.hProcess, 5'000);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
};

} // namespace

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

constexpr DWORD fixture_installed = 10;
constexpr DWORD fixture_reused = 11;
constexpr DWORD fixture_cancelled = 12;
constexpr DWORD fixture_failed = 13;

} // namespace

TEST_CLASS(ProvisioningTests)
{
  public:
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
        const std::array<unsigned long, 8> valid{1, 4, 1, 2, 3, 4, ERROR_SUCCESS_REBOOT_REQUIRED, 2};
        const auto record = prep::detail::decode_machine_recovery(valid);
        Assert::IsTrue(record.state == prep::MachineRecoveryState::Restart);
        Assert::AreEqual(static_cast<unsigned long>(ERROR_SUCCESS_REBOOT_REQUIRED), record.restart_code);

        for (const auto corrupt_word : {0u, 1u, 6u, 7u})
        {
            auto corrupt = valid;
            corrupt[corrupt_word] = 99;
            fails_with(prep::Failure::Integrity, [&] { prep::detail::decode_machine_recovery(corrupt); });
        }

        const auto current = prep::detail::current_machine_boot();
        Assert::IsFalse(current.id == prep::detail::MachineBootId{});
        Assert::IsTrue(current.id == prep::detail::current_machine_boot().id);
        Assert::IsTrue(current.sequence > 0);
        Assert::AreEqual(current.sequence, prep::detail::current_machine_boot().sequence);
    }

    TEST_METHOD(ManagedInstallerReceivesWindowsAndProfileFolders)
    {
        const Worker worker;
        const ManagedFixture installer(fixture_binary(), worker.target, "windows-folders");
        const auto result = installer.execute();
        const auto diagnostic = result.reason + " (exit " +
                                std::to_string(result.exit_code.value_or(ERROR_GEN_FAILURE)) + ") " +
                                result.diagnostics;
        const std::wstring message(diagnostic.begin(), diagnostic.end());
        Assert::IsTrue(result.outcome == prep::MachineInstallOutcome::Installed, message.c_str());
    }

    TEST_METHOD(ManagedRecoveryDecodesTheWindowsBootSequence)
    {
        using enum prep::MachineInstallOutcome;
        constexpr auto sdk_scope = (1UL << static_cast<unsigned>(prep::MachineComponent::WindowsSdk)) |
                                   (1UL << static_cast<unsigned>(prep::MachineComponent::NetFxSdk));
        const prep::detail::MachineRecoveryData valid{2,         4, 1, 2, 3, 4, ERROR_SUCCESS_REBOOT_REQUIRED,
                                                      sdk_scope, 41};
        const auto record = prep::detail::decode_machine_recovery(valid);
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
        fails_with(prep::Failure::Integrity, [&] { prep::detail::decode_machine_recovery(invalid); });
        fails_with(prep::Failure::Integrity,
                   [&] { prep::detail::decode_machine_recovery(std::span(valid).first(8)); });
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
        verify("missing", ERROR_SUCCESS, Failed);
        verify("fail", 23, Failed);
        verify("restart", ERROR_SUCCESS_REBOOT_REQUIRED, RestartRequired);
        verify("reboot_started", ERROR_SUCCESS_REBOOT_INITIATED, RestartRequired);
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
        const env::VersionConstraint compatible{env::Version{4, 6}};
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
        recipe.payload.sha256 = dh::artifacts::measure(recipe.payload.file).sha256;
        Assert::IsTrue(std::get<prep::Unavailable>(preview()).failure == prep::Failure::Unavailable);
    }

    TEST_METHOD(NetFxInstallerSuccessRequiresTheSelectedPinAndRetryReusesUsableSdk)
    {
        using enum prep::MachineInstallOutcome;
        const auto pinned = prep::netfx_developer_pack_version;
        const env::VersionConstraint required{env::Version{4, 6}};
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

                    return env::inspect(
                        required, {detected ? env::ObservationState::present : env::ObservationState::missing,
                                   detected,
                                   {}});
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
        DWORD pid{};
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (!pid)
        {
            std::ifstream(pid_file) >> pid;
            Assert::IsTrue(std::chrono::steady_clock::now() < deadline);
            std::this_thread::yield();
        }

        const auto child = OpenProcess(SYNCHRONIZE, FALSE, pid);
        Assert::IsNotNull(child);
        const auto recovering = fixture.launch(L"recovering");
        wait_for_file(fixture.worker.directory / "recovering-waiting");
        Assert::IsTrue(TerminateProcess(owner.process.hProcess, ERROR_OPERATION_ABORTED) != 0);
        Assert::AreEqual(static_cast<DWORD>(ERROR_OPERATION_ABORTED), owner.status());
        const auto child_status = WaitForSingleObject(child, 8000);
        CloseHandle(child);

        Assert::AreEqual(static_cast<DWORD>(WAIT_OBJECT_0), child_status);
        Assert::AreEqual(fixture_installed, recovering.status());
        Assert::IsTrue(fixture.launches() == (std::vector<std::string>{"owner", "recovering"}));
    }

    TEST_METHOD(ManagedAuthorityBoundaryUsesTheActualWorkerToken)
    {
        using enum prep::MachineInstallOutcome;
        const Worker worker;
        if (prep::has_machine_install_authority())
        {
            Assert::Fail(
                L"[DarkHephy qualification skipped] This denial case requires a standard Windows worker.");
        }

        const auto unprotected_profile = worker.source / "profile.json";
        write(unprotected_profile, R"({"schema":1})");
        fails_with(prep::Failure::Denied,
                   [&] { static_cast<void>(prep::read_machine_install_profile(unprotected_profile)); });
        const ManagedFixture installer(fixture_binary(), worker.target, "success");
        bool entered = false;
        const auto result = prep::run_machine_install_phase({}, [&](const auto &) {
            entered = true;
            return false;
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

        Assert::IsTrue(prep::has_machine_install_authority(),
                       L"Blocked: managed installer qualification requires an elevated worker.");
        const fs::path payload(protected_fixture);
        Assert::IsTrue(fs::is_regular_file(payload), L"Blocked: managed installer fixture is missing.");
        Assert::IsTrue(dh::artifacts::measure(payload).sha256 ==
                       dh::artifacts::measure(fixture_binary()).sha256);
        const ManagedFixture installer(payload, worker.target, "success");
        const std::array components{managed_scope.component};
        const auto blocked =
            prep::run_machine_install_phase(components, [&](const prep::MachineInstall &install) {
                const auto result = install(
                    installer.action, [&] { return installer.policy; },
                    [&](auto) { return installer.probe(); }, false);
                Assert::IsTrue(result.outcome == Installed, dh::from_utf8(result.reason).c_str());
                Assert::IsTrue(installer.probe().state == env::InspectionState::satisfied);
                return true;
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

        Assert::IsTrue(prep::has_machine_install_authority(),
                       L"Blocked: managed installer qualification requires an elevated worker.");

        const fs::path payload(protected_fixture);
        Assert::IsTrue(fs::is_regular_file(payload), L"Blocked: managed installer fixture is missing.");
        Assert::IsTrue(dh::artifacts::measure(payload).sha256 ==
                       dh::artifacts::measure(fixture_binary()).sha256);
        Assert::IsFalse(prep::machine_recovery_blocker().has_value(), L"Use a clean disposable worker");
        const auto boot = prep::detail::current_machine_boot();
        Assert::IsTrue(boot.full && boot.sequence > 1, L"Start the disposable guest with Restart");

        const Worker worker;
        const ManagedFixture fixture(payload, worker.target, "restart");
        const std::array components{managed_scope.component};
        const auto install_fixture = [&](const prep::MachineInstall &install) {
            return install(
                fixture.action, [&] { return fixture.policy; }, [&](auto) { return fixture.probe(); }, false);
        };
        const auto launch = prep::run_machine_install_phase(components, [&](const auto &install) {
            Assert::IsTrue(install_fixture(install).outcome == RestartRequired);
            return false;
        });
        Assert::IsFalse(launch.has_value(), launch ? dh::from_utf8(launch->reason).c_str() : L"");
        Assert::IsTrue(fixture.probe().state == env::InspectionState::satisfied);
        bool entered = false;
        const auto early = prep::run_machine_install_phase(components, [&](const auto &) {
            entered = true;
            return false;
        });
        Assert::IsFalse(entered);
        Assert::IsTrue(early && early->outcome == RestartRequired);
        const auto standard = prep::machine_recovery_blocker();
        Assert::IsTrue(standard && standard->outcome == RestartRequired);

        // Decrement the fixture's saved boot sequence to simulate a reboot.
        HKEY key{};
        constexpr auto recovery_key = L"SOFTWARE\\DarkHephy.ManagedMachine.v1";
        constexpr auto recovery_value = L"Recovery";
        Assert::AreEqual(static_cast<LSTATUS>(ERROR_SUCCESS),
                         RegOpenKeyExW(HKEY_LOCAL_MACHINE, recovery_key, 0,
                                       KEY_QUERY_VALUE | KEY_SET_VALUE | KEY_WOW64_64KEY, &key));
        prep::detail::MachineRecoveryData data{};
        DWORD size = sizeof data;
        const auto read = RegQueryValueExW(key, recovery_value, nullptr, nullptr,
                                           reinterpret_cast<BYTE *>(data.data()), &size);
        if (read == ERROR_SUCCESS && size == sizeof data)
        {
            data.back() = boot.sequence - 1;
        }

        const auto saved = read == ERROR_SUCCESS && size == sizeof data
                               ? RegSetValueExW(key, recovery_value, 0, REG_BINARY,
                                                reinterpret_cast<const BYTE *>(data.data()), size)
                               : ERROR_INVALID_DATA;
        RegCloseKey(key);
        Assert::AreEqual(static_cast<LSTATUS>(ERROR_SUCCESS), saved);

        const auto post_boot = prep::machine_recovery_blocker();
        Assert::IsTrue(post_boot && post_boot->outcome == Failed);
        const std::array unrelated{prep::MachineComponent::VcRuntime};
        const auto wrong_scope =
            prep::run_machine_install_phase(unrelated, [](const auto &) { return false; });
        Assert::IsTrue(wrong_scope && wrong_scope->outcome == Failed);
        const auto recovered = prep::run_machine_install_phase(components, [&](const auto &install) {
            Assert::IsTrue(install_fixture(install).outcome == Reused);
            return fixture.probe().state == env::InspectionState::satisfied;
        });
        Assert::IsFalse(recovered.has_value(), recovered ? dh::from_utf8(recovered->reason).c_str() : L"");
        Assert::IsFalse(prep::machine_recovery_blocker().has_value());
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
                try
                {
                    prep::prepare(action, worker.target, grants, [stop] { return stop.stop_requested(); });
                    result.set_exception(
                        std::make_exception_ptr(std::logic_error("Contender unexpectedly succeeded")));
                }
                catch (const prep::Error &error)
                {
                    result.set_value(error.failure);
                }
            });
            Assert::IsTrue(cancelled.wait_for(std::chrono::milliseconds(150)) == std::future_status::timeout);
            contender.request_stop();
            contender.join();
            Assert::IsTrue(cancelled.get() == prep::Failure::Cancelled);
            Assert::IsFalse(fs::exists(action.destination));
        }

        fs::remove(worker.directory / "hold-installer");
        Assert::IsTrue(prep::prepare(action, worker.target, grants) == prep::Outcome::Installed);
        Assert::IsTrue(prep::prepare(action, worker.target, grants) == prep::Outcome::Reused);
        Assert::IsFalse(fs::exists(workspace(action)));
    }
};
} // namespace tests
