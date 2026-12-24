#include "managed_support.hpp"
#include <array>
#include <test_support/result_test/assertions.hpp>
#include <thread>

namespace tests
{
TEST_CLASS(ManagedProvisioningTests)
{
  public:
    TEST_METHOD(ManagedProcessRejectsInvalidEncodingBeforeLaunchCallback)
    {
        const Worker worker;
        const ManagedFixture installer(fixture_binary(), worker.target, "success");
        auto recipe = installer.action.install;
        recipe.arguments.emplace_back("\xff");
        bool entered = false;
        const auto result = prep::detail::run_machine_installer(recipe, worker.target, {}, [&] {
            entered = true;
            return dh::Result<void>::success();
        });
        const auto *error = result.error_if();
        Assert::IsTrue(error && error->code == dh::ErrorCode::IoFailure &&
                       error->message == "Cannot decode UTF-8 path");
        Assert::IsFalse(entered);
        Assert::IsTrue(fs::is_empty(worker.target));
    }

    TEST_METHOD(MachineHandoffRejectsUnplannedPrerequisitesAndStopsOnRestart)
    {
        using enum prep::MachineInstallOutcome;
        const env::RequirementId compiler{env::RequirementKind::tool, "msvc"};
        const dh::DependencyInspection missing{
            compiler, env::inspect({}, {env::ObservationState::missing, {}, "fixture"}), true,
            prep::MachineComponent::Msvc, dh::DependencyScope::Machine};
        const std::array planned{dh::PlannedDependency{missing, dh::DependencyDisposition::Preparable}};
        prep::MachineInstallAction action{};
        action.install.scope.component = prep::MachineComponent::Msvc;
        const std::array actions{action, action};
        std::vector<dh::DependencyInspection> facts{missing};
        size_t probes = 0;
        size_t launches = 0;
        std::vector<prep::MachineInstallOutcome> outcomes;
        const prep::MachineHandoff handoff{
            [&] {
                ++probes;
                return dh::Result<std::vector<dh::DependencyInspection>>::success(facts);
            },
            {},
            {},
            [&](const auto &, const auto &result) {
                outcomes.push_back(result.outcome);
                return dh::Result<void>::success();
            }};
        const prep::MachineInstall install = [&](const auto &, const auto &, const auto &, bool) {
            ++launches;
            return prep::MachineInstallResult{RestartRequired, 3010};
        };

        auto windows_sdk = missing;
        windows_sdk.id.name = "windows_sdk";
        windows_sdk.machine_component = prep::MachineComponent::WindowsSdk;
        facts.push_back(windows_sdk);
        const auto mismatch = prep::prepare_machine_requirements(planned, actions, handoff, install);
        Assert::IsTrue(mismatch.error_if() && mismatch.error_if()->code == dh::ErrorCode::DependencyFailure);
        Assert::IsTrue(launches == 0 && outcomes.empty());

        facts.pop_back();
        const auto incomplete = prep::prepare_machine_requirements(planned, actions, handoff, install);
        Assert::IsTrue(incomplete.value_if() && !*incomplete.value_if());
        Assert::IsTrue(launches == 1 && probes == 2);
        Assert::IsTrue(outcomes == std::vector{RestartRequired});
    }

    TEST_METHOD(ManagedProcessWaitsForChildAndIndependentlyVerifiesItsResult)
    {
        using enum prep::MachineInstallOutcome;
        const Worker worker;
        const ManagedFixture installer(fixture_binary(), worker.target, "noisy");
        Assert::IsTrue(installer.probe().state == env::InspectionState::missing);
        const auto result = installer.execute();
        Assert::IsTrue(result.outcome == Installed);
        Assert::IsTrue(result.exit_code == 0UL);
        Assert::IsTrue(result.verified && result.verified->version == version);
        Assert::IsTrue(result.diagnostics.find("controlled managed installer") != std::string::npos);
        Assert::IsTrue(result.diagnostics.find("controlled installer stderr") != std::string::npos);
        Assert::IsTrue(result.diagnostics.find("output truncated") != std::string::npos);
        Assert::IsTrue(result.diagnostics.size() <= 8250);
        Assert::IsTrue(installer.probe().state == env::InspectionState::satisfied);
        const auto marker = worker.target / "child-started";
        Assert::IsTrue(fs::remove(marker));
        Assert::IsTrue(installer.execute().outcome == Reused);
        Assert::IsFalse(fs::exists(marker));
    }

    TEST_METHOD(ManagedInstallRejectsRevokedGrantChangedArgumentsAndModifiedPayload)
    {
        using enum prep::MachineInstallOutcome;
        const Worker worker;
        const auto payload = worker.source / "managed.exe";
        fs::copy_file(fixture_binary(), payload);
        ManagedFixture installer(payload, worker.target, "success");
        const auto recipe = installer.action.recipe;
        installer.policy.grants.clear();
        auto result = installer.execute();
        Assert::IsTrue(result.outcome == Failed && result.reason.find("grant") != std::string::npos);
        installer.policy.grants.emplace(recipe, managed_scope);
        installer.policy.recipes.at(recipe).arguments.push_back("changed argument");
        result = installer.execute();
        Assert::IsTrue(result.outcome == Failed &&
                       result.reason.find("arguments changed") != std::string::npos);
        installer.policy.recipes.at(recipe) = installer.action.install;
        std::ofstream(payload, std::ios::app).put('x');
        result = installer.execute();
        Assert::IsTrue(result.outcome == Failed &&
                       result.reason.find("payload changed") != std::string::npos);
        Assert::IsTrue(fs::is_empty(worker.target));
    }

    TEST_METHOD(ManagedLayoutChangesFailBothPreviewAndExecutionRecheck)
    {
        const Worker worker;
        const auto payload = worker.source / "managed.exe";
        fs::copy_file(fixture_binary(), payload);
        const auto package = worker.source / "package.cab";
        write(package, "package");
        ManagedFixture installer(payload, worker.target, "success");
        auto &recipe = installer.policy.recipes.at(installer.action.recipe);
        recipe.layout_sha256 =
            dh::testing::expect_value(prep::detail::machine_layout_identity(worker.source));
        installer.action.install = recipe;
        const auto preview = [&] {
            return prep::preview_machine_install(managed_scope.component, installer.action.required,
                                                 installer.policy);
        };
        Assert::IsTrue(std::holds_alternative<prep::MachineInstallAction>(preview()));
        for (const auto *contents : {"different", ""})
        {
            if (*contents)
            {
                write(package, contents);
            }
            else
            {
                fs::remove(package);
            }

            const auto blocked = preview();
            Assert::IsTrue(std::get<prep::Unavailable>(blocked).failure == prep::Failure::Integrity);
            const auto result = installer.execute();
            Assert::IsTrue(result.outcome == prep::MachineInstallOutcome::Failed);
            Assert::IsTrue(result.reason.find("layout SHA-256 changed") != std::string::npos);
        }

        Assert::IsTrue(fs::is_empty(worker.target));
    }

    TEST_METHOD(SharedInstallerReprobesAnExactVersionAndNeverLaunchesAgain)
    {
        using enum prep::MachineInstallOutcome;
        const Worker worker;
        ManagedFixture installer(fixture_binary(), worker.target, "success");
        installer.action.install.layout_sha256 = std::string(64, 'a');
        auto other = installer.action.install;
        other.scope.component = prep::MachineComponent::Msvc;
        Assert::IsTrue(installer.action.install.shares_installer_with(other));
        other.arguments.push_back("--other");
        Assert::IsFalse(installer.action.install.shares_installer_with(other));
        unsigned launches = 0;
        const auto check = [&](std::optional<env::Version> detected) {
            return prep::detail::execute_machine_install(
                installer.action,
                [&](auto exact) {
                    Assert::IsTrue(exact == version);
                    const auto state =
                        detected ? env::ObservationState::present : env::ObservationState::missing;
                    return dh::Result<env::Inspection>::success(
                        env::inspect(installer.action.required, {state, detected, {}}));
                },
                [&] {
                    ++launches;
                    return prep::MachineInstallResult{Installed};
                },
                {}, true);
        };
        Assert::IsTrue(check(version).outcome == Reused);
        Assert::IsTrue(check({}).outcome == Failed);
        Assert::IsTrue(check(env::Version{99, 0, 0, 0}).outcome == Failed);
        Assert::AreEqual(0u, launches);
    }

    TEST_METHOD(ManagedInstallCancelsTheChildTreeAfterTheParentExits)
    {
        using enum prep::MachineInstallOutcome;
        const Worker worker;
        const ManagedFixture installer(fixture_binary(), worker.target, "cancel");
        const auto result = installer.execute([&] { return fs::exists(worker.target / "child-started"); });
        Assert::IsTrue(result.outcome == Cancelled);
        std::this_thread::sleep_for(std::chrono::milliseconds(3100));
        Assert::IsTrue(installer.probe().state == env::InspectionState::missing);
    }
};
} // namespace tests
