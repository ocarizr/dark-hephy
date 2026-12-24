#include "engine_contract_fixture.hpp"

namespace tests
{
TEST_CLASS(WorkflowEnvironmentTests)
{
  public:
    TEST_METHOD(EnvironmentBindingsAcceptCompatibleInheritedPinsAndGuardUninspectedExecution)
    {
        const auto file = expect_value(dh::parse(R"(format 1
pipeline default_qa { environment = "engine.default" validate }
pipeline custom_qa { environment = "child" validate }
pipeline prepare { setup }
environment child { extends = "parent" tool kit { version = "3.1.0" } }
environment parent { extends = "engine.default" tool kit { version = "3.1" } }
engine unreal { project = "Game.uproject" }
)"));
        expect_value(dh::validate_bindings(file));
        const auto legacy = expect_value(dh::plan(file, "default_qa", adapters, dh::HostTarget::Windows));
        Assert::IsTrue(legacy.steps().at(0).operation == dh::Operation::Validate);
        for (const auto name : {"custom_qa", "prepare"})
        {
            const auto preview = expect_value(dh::plan(file, name, adapters, dh::HostTarget::Windows));
            Assert::IsTrue(preview.environment().status == dh::EnvironmentPlanStatus::Uninspected);
            size_t started = 0;
            expect_failure(dh::execute_plan(preview,
                                            [&](const dh::ResolvedStep &, size_t) {
                                                ++started;
                                                return 0;
                                            }),
                           "The workflow environment is not ready for execution");
            Assert::AreEqual(size_t{0}, started);
        }

        expect_failure(dh::plan(file, "setup", adapters, dh::HostTarget::Windows));
    }

    TEST_METHOD(PreparationRequiresSetupAndOnlyDefersMissingDependencies)
    {
        using enum dh::environment::RequirementKind;
        using enum dh::environment::ObservationState;
        const auto file = expect_value(dh::parse(R"(format 1
engine unreal { project = "Game.uproject" }
environment studio { }
pipeline check_studio { environment = "studio" validate }
pipeline setup_studio { environment = "studio" setup }
)"));
        const dh::environment::Version version{1, 2};
        const auto required = dh::environment::VersionConstraint::exact(version);
        const auto inspect = [&](const dh::WorkflowEnvironment &selected) {
            Assert::IsTrue(selected.recipe == "studio");
            return dh::Result<std::optional<dh::EnvironmentInspection>>::success(dh::EnvironmentInspection{
                {{{sdk, "missing"}, dh::environment::inspect(required, {missing, {}, "Missing"}), false},
                 {{tool, "installed"},
                  dh::environment::inspect(required, {present, version, "Installed"}),
                  false}},
                {}});
        };

        size_t preparation_requests = 0;
        const auto prepare =
            [&](const dh::DependencyInspection &dependency) -> dh::Result<dh::provisioning::Preview> {
            Assert::IsTrue(dependency.id.name == "missing");
            ++preparation_requests;
            return dh::Result<dh::provisioning::Preview>::success(dh::provisioning::Action{
                dependency.id, version, "stage", "active", dh::provisioning::Provider::StagedDirectory, {}});
        };

        const auto blocked = expect_value(dh::plan(file, "check_studio", adapters, dh::HostTarget::Windows,
                                                   {.inspect = inspect, .find_preparation = prepare}));
        Assert::IsTrue(blocked.environment().status == dh::EnvironmentPlanStatus::Blocked);
        Assert::IsTrue(blocked.environment().actions.empty());
        Assert::AreEqual(size_t{0}, preparation_requests);

        const auto preparable = expect_value(dh::plan(file, "setup_studio", adapters, dh::HostTarget::Windows,
                                                      {.inspect = inspect, .find_preparation = prepare}));
        const auto &environment = preparable.environment();
        Assert::IsTrue(environment.status == dh::EnvironmentPlanStatus::Preparable);
        Assert::AreEqual(size_t{1}, preparation_requests);
        Assert::IsTrue(environment.requirements.at(0).disposition == dh::DependencyDisposition::Reused);
        Assert::IsTrue(environment.requirements.at(1).disposition == dh::DependencyDisposition::Preparable);
        Assert::IsTrue(environment.actions.at(0).id == environment.requirements.at(1).dependency.id);
    }

    TEST_METHOD(ManagedMachineInstallPreventsAnyPlanExecution)
    {
        using namespace dh;
        using namespace dh::provisioning;
        const auto file = expect_value(dh::parse(R"(format 1
engine studio { project = "Game.uproject" scenes = { harbor = "/Game/Harbor" } }
store qa { provider = "directory" path = "out" }
pipeline qa {
    setup
    validate
    package { scenes = ["harbor"] strict = true }
    publish { to = "qa" }
}
)"));
        const auto resolved = expect_value(dh::plan(
            file, "qa", adapters, HostTarget::Windows,
            {.inspect =
                 [](const WorkflowEnvironment &) {
                     EnvironmentInspection evidence;
                     for (const auto component :
                          {MachineComponent::Msvc, MachineComponent::WindowsSdk, MachineComponent::NetFxSdk})
                     {
                         const auto kind = component == MachineComponent::Msvc
                                               ? environment::RequirementKind::tool
                                               : environment::RequirementKind::sdk;
                         evidence.requirements.push_back(
                             {{kind, std::string(component_name(component))},
                              environment::inspect({},
                                                   {environment::ObservationState::missing, {}, "Missing"}),
                              true,
                              component,
                              DependencyScope::Machine});
                     }

                     return Result<std::optional<EnvironmentInspection>>::success(std::move(evidence));
                 },
             .find_machine_installation =
                 [](MachineComponent selected, const environment::VersionConstraint &) {
                     if (selected == MachineComponent::NetFxSdk)
                     {
                         return Result<MachineInstallPreview>::success(MachineInstallAction{
                             "developer-pack",
                             {{managed_install_revision, MachinePlatform::Win64, selected},
                              netfx_developer_pack_version,
                              {"developer-pack.exe", {}},
                              {"/install", "/quiet", "/norestart"}},
                             {}});
                     }

                     return Result<MachineInstallPreview>::success(
                         MachineInstallAction{std::string(component_name(selected)),
                                              {{managed_install_revision, MachinePlatform::Win64, selected},
                                               {14, 51},
                                               {"pinned.exe", {}},
                                               {"/quiet"}},
                                              {}});
                 }}));
        Assert::IsTrue(resolved.environment().status == EnvironmentPlanStatus::Preparable);
        const auto &installs = resolved.environment().machine_installs;
        Assert::AreEqual(size_t{3}, installs.size());
        Assert::IsTrue(installs[0].install.shares_installer_with(installs[2].install));
        Assert::IsFalse(installs[0].install.shares_installer_with(installs[1].install));
        Assert::IsTrue(resolved.steps().back().publish.has_value());
        bool started = false;
        bool verified = false;
        expect_failure(dh::execute_plan(
                           resolved,
                           [&](const ResolvedStep &, size_t) {
                               started = true;
                               return 0;
                           },
                           [&](const EnvironmentPlan &) {
                               verified = true;
                               return Result<void>::success();
                           }),
                       "Complete managed machine setup in a separate worker invocation");
        Assert::IsFalse(started);
        Assert::IsFalse(verified);
    }

    TEST_METHOD(ExecutesEnvironmentBeforeDependentOperationsAndKeepsStepNumbers)
    {
        const auto file = expect_value(dh::parse(R"(format 1
engine unreal { project = "Game.uproject" }
environment studio {}
pipeline qa { environment = "studio" setup validate package }
)"));
        const auto resolved = expect_value(dh::plan(
            file, "qa", adapters, dh::HostTarget::Windows, {.inspect = [](const dh::WorkflowEnvironment &) {
                return dh::Result<std::optional<dh::EnvironmentInspection>>::success(
                    dh::EnvironmentInspection{});
            }}));
        bool verified = false;
        std::vector<size_t> started;
        const auto perform = [&](const dh::ResolvedStep &, size_t step) {
            Assert::IsTrue(verified);
            started.push_back(step);
            return 0;
        };
        expect_failure(dh::execute_plan(resolved, perform,
                                        [](const dh::EnvironmentPlan &) {
                                            return dh::Result<void>::failure(
                                                {dh::ErrorCode::Cancelled, "Run cancelled"});
                                        }),
                       dh::ErrorCode::Cancelled, "Run cancelled");
        Assert::IsTrue(started.empty());
        Assert::AreEqual(
            0, expect_value(dh::execute_plan(resolved, perform, [&](const dh::EnvironmentPlan &environment) {
                Assert::IsTrue(environment.recipe == "studio");
                verified = true;
                return dh::Result<void>::success();
            })));
        Assert::IsTrue(started == std::vector<size_t>{2, 3});
    }
};
} // namespace tests
