#include "engine_contract_fixture.hpp"

#include <type_traits>

namespace tests
{
using PackageObservation = decltype(dh::ResolvedPackageOptions::project_snapshot);
using NamingObservation = decltype(dh::PackageNamingEvidence::project_snapshot);
static_assert(std::is_same_v<PackageObservation, std::optional<dh::SourceSnapshot>>);
static_assert(std::is_same_v<NamingObservation, PackageObservation>);
static_assert(!std::is_assignable_v<PackageObservation &, std::string>);
static_assert(!std::is_assignable_v<PackageObservation &, dh::EditorSourceEvidence>);

TEST_CLASS(WorkflowPublicationTests)
{
  public:
    TEST_METHOD(ContainerModesBindIndependentlyOfArchiveAndRequireQualifiedIoStore)
    {
        const auto definition = expect_value(dh::parse(R"(format 2
engine studio { project = "Harbor.uproject" scenes = { harbor = "/Game/Maps/Harbor" } }
pipeline legacy { package { scenes = [@harbor] strict = true } }
pipeline pak { package { scenes = [@harbor] container = pak } }
pipeline io { package { scenes = [@harbor] strict = true container = iostore archive = zip } }
pipeline inherited { package { scenes = [@harbor] container = project_default } }
)"));
        const dh::PlanningOptions options{.qualify_build = [](const auto &, const auto &) {
            return dh::Result<std::string>::success("Harbor");
        }};
        const auto legacy =
            expect_value(dh::plan(definition, "legacy", adapters, dh::HostTarget::Windows, options));
        const auto pak =
            expect_value(dh::plan(definition, "pak", adapters, dh::HostTarget::Windows, options));
        Assert::IsFalse(legacy.steps()[0].package.container.has_value());
        Assert::IsTrue(pak.steps()[0].package.container == dh::PackageContainer::Pak);
        for (const auto *name : {"io", "inherited"})
        {
            expect_failure(dh::plan(definition, name, adapters, dh::HostTarget::Windows, options));
        }

        constexpr dh::Capability capabilities[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage,
            dh::Capability::PackageIoStore};
        const dh::EngineAdapter upgraded{"studio", capabilities};
        const auto io = expect_value(
            dh::plan(definition, "io", std::span(&upgraded, 1), dh::HostTarget::Windows, options));
        Assert::IsTrue(io.steps()[0].package.container == dh::PackageContainer::IoStore);
        Assert::IsTrue(io.steps()[0].package.archive == dh::PackageArchive::Zip);
        const auto inherited = expect_value(
            dh::plan(definition, "inherited", std::span(&upgraded, 1), dh::HostTarget::Windows, options));
        Assert::IsTrue(inherited.steps()[0].package.container == dh::PackageContainer::ProjectDefault);
    }

    TEST_METHOD(ContentPoliciesBindPerPackage)
    {
        const auto definition = expect_value(dh::parse(R"(format 2
engine studio { project = "Harbor.uproject" scenes = { harbor = "/Game/Maps/Harbor" } }
pipeline qa {
    setup
    package { configuration = shipping scenes = [@harbor] strict = true content_policy = @prototype }
}
pipeline production {
    let selected = @production
    package { configuration = development scenes = [@harbor] content_policy = $selected }
    package { scenes = [@harbor] content_policy = @prototype }
    package
}
content_policy prototype {
    editor_content = report
    restricted_content = report
    restricted_paths = ["/Game/Temporary/"]
    allowed_paths = ["/game/temporary/Keep"]
}
content_policy production { editor_content = block }
)"));
        expect_value(dh::validate_bindings(definition, dh::HostTarget::Windows));
        const dh::PlanningOptions options{.qualify_build = [](const auto &, const auto &) {
            return dh::Result<std::string>::success("Harbor");
        }};
        const auto qa = expect_value(dh::plan(definition, "qa", adapters, dh::HostTarget::Windows, options));
        const auto production =
            expect_value(dh::plan(definition, "production", adapters, dh::HostTarget::Windows, options));
        Assert::IsTrue(qa.steps()[1].package.strict == true);
        Assert::IsTrue(qa.steps()[1].package.content_policy->name == "prototype");
        Assert::IsTrue(production.steps()[0].package.content_policy->policy.editor_content ==
                       dh::content::Severity::Block);
        Assert::IsTrue(production.steps()[1].package.content_policy->policy ==
                       qa.steps()[1].package.content_policy->policy);
        Assert::IsFalse(production.steps()[2].package.content_policy.has_value());
        const auto &capabilities = production.steps()[0].required_capabilities;
        Assert::IsTrue(std::ranges::find(capabilities, dh::Capability::PackageContentPolicy) !=
                       capabilities.end());
    }

    TEST_METHOD(ContentPolicyRequiresScenesAndStopsAfterFailedPackage)
    {
        const auto definition = expect_value(dh::parse(R"(format 2
engine studio { project = "Harbor.uproject" scenes = { harbor = "/Game/Maps/Harbor" } }
content_policy review { editor_content = report }
content_policy maps { unlisted_maps = block }
store qa { provider = directory path = "qa" }
pipeline inspect { package { scenes = [@harbor] content_policy = @review } }
pipeline guarded { package { scenes = [@harbor] content_policy = @maps } }
pipeline ordinary { package { content_policy = @review } }
pipeline export_zip { package { scenes = [@harbor] strict = true archive = zip content_policy = @review } }
pipeline deliver {
    package { scenes = [@harbor] strict = true content_policy = @review }
    package { scenes = [@harbor] strict = true content_policy = @maps }
    publish { to = @qa }
}
)"));
        expect_value(dh::require_content_policy_execution_supported(definition, "inspect"));
        const auto plan = expect_value(dh::plan(definition, "inspect", adapters, dh::HostTarget::Windows));
        size_t executed = 0;
        Assert::AreEqual(0, expect_value(dh::execute_plan(plan, [&](const auto &, size_t) {
                             ++executed;
                             return 0;
                         })));
        Assert::IsTrue(executed == 1);
        expect_value(dh::require_content_policy_execution_supported(definition, "guarded"));
        const auto guarded_plan =
            expect_value(dh::plan(definition, "guarded", adapters, dh::HostTarget::Windows));
        Assert::IsTrue(guarded_plan.steps().front().package.content_policy->policy.unlisted_maps ==
                       dh::content::Severity::Block);
        Assert::AreEqual(0, expect_value(dh::execute_plan(guarded_plan, [&](const auto &, size_t) {
                             ++executed;
                             return 0;
                         })));
        expect_failure(dh::require_content_policy_execution_supported(definition, "ordinary"));
        expect_value(dh::require_content_policy_execution_supported(definition, "export_zip"));
        const auto deliver = expect_value(dh::plan(definition, "deliver", adapters, dh::HostTarget::Windows));
        Assert::AreEqual(size_t{2}, deliver.steps().back().publish->package_step);
        std::vector<size_t> attempts;
        Assert::AreEqual(1, expect_value(dh::execute_plan(deliver, [&](const auto &, size_t step) {
                             attempts.push_back(step);
                             return step == 2 ? 1 : 0;
                         })));
        Assert::IsTrue(attempts == std::vector<size_t>{1, 2});
    }

    TEST_METHOD(SyntheticEngineNamesDoNotDependOnProviderSpelling)
    {
        const auto definition = expect_value(dh::parse(R"(format 2
engine unreal { project = "Harbor.uproject" }
pipeline drops {
    validate
    package { name = "${engine}-${configuration}" }
}
)"));
        constexpr dh::Capability capabilities[]{dh::Capability::AssetValidation, dh::Capability::Packaging};
        const dh::EngineAdapter descriptor{"unreal", capabilities};
        const auto plan =
            expect_value(dh::plan(definition, "drops", std::span(&descriptor, 1), dh::HostTarget::Windows));
        Assert::IsTrue(plan.steps()[0].operation == dh::Operation::Validate);
        Assert::IsTrue(plan.steps()[1].package.name == "unreal-Development");
        const auto repeat =
            expect_value(dh::plan(definition, "drops", std::span(&descriptor, 1), dh::HostTarget::Windows));
        Assert::IsTrue(plan.steps() == repeat.steps());

        const dh::EngineAdapter branded{"unreal", capabilities, {"Studio"}};
        const auto alternate =
            expect_value(dh::plan(definition, "drops", std::span(&branded, 1), dh::HostTarget::Windows));
        Assert::IsTrue(alternate.steps()[1].package.name == "Studio-Development");
        Assert::IsTrue(alternate.steps()[1].build == plan.steps()[1].build);
        Assert::IsTrue(expect_value(plan.steps()[1].build->identity(plan.engine().provider)) ==
                       expect_value(repeat.steps()[1].build->identity(repeat.engine().provider)));
    }

    TEST_METHOD(UsesNamingRulesAndCarriesTheSameTypedSourceEvidenceAcrossPlans)
    {
        const auto file = expect_value(dh::parse(R"(format 2
engine studio { project = "Harbor.uproject" }
pipeline qa {
    package { configuration = shipping }
    package { name = "Build-${revision}-${changelist}" }
}
)"));
        constexpr dh::Capability capabilities[]{dh::Capability::Packaging};
        const dh::EngineAdapter descriptor{
            "studio", capabilities, {"Studio", [](const dh::ResolvedBuild &build) {
                                         return dh::Result<bool>::success(build.target == "StockGame");
                                     }}};
        const auto planned_step = [&](std::size_t index) {
            const dh::SourceSnapshot snapshot{dh::SourceSnapshotState::Verified, 81, 56, "verified fixture"};
            const dh::PlanningOptions observations{
                .qualify_build = [](const auto &,
                                    const auto &) { return dh::Result<std::string>::success("StockGame"); },
                .inspect_package_naming =
                    [snapshot](const auto &, auto) {
                        return dh::Result<dh::PackageNamingEvidence>::success(dh::PackageNamingEvidence{
                            .source_revision = "81", .source_changelist = 81, .project_snapshot = snapshot});
                    }};
            const auto plan = expect_value(
                dh::plan(file, "qa", std::span(&descriptor, 1), dh::HostTarget::Windows, observations));
            return plan.steps().at(index);
        };
        auto original = planned_step(0);
        const auto retained = std::move(original);
        Assert::IsTrue(retained == planned_step(0));
        Assert::IsTrue(retained.package.name == "Harbor-Win64-Shipping");
        Assert::IsTrue(expect_value(retained.build->identity("studio")).target == "StockGame");
        const dh::SourceSnapshot snapshot{dh::SourceSnapshotState::Verified, 81, 56, "verified fixture"};
        Assert::IsTrue(retained.package.project_snapshot == snapshot);
        Assert::IsTrue(retained.engine_operation().package.project_snapshot == snapshot);
        Assert::IsTrue(dh::requires_project_snapshot(retained));
        const auto named = planned_step(1);
        Assert::IsTrue(named.package.name == "Build-81-81");
        Assert::IsTrue(named.package.project_snapshot == snapshot);
    }

    TEST_METHOD(PackageObservationPresenceAndEverySnapshotFieldMatter)
    {
        using dh::SourceSnapshot;
        using dh::SourceSnapshotState;
        const dh::ResolvedStep absent{};
        auto revision_only = absent;
        revision_only.package.source_revision = "git-fixture";
        Assert::IsTrue(absent.package == dh::ResolvedPackageOptions{});
        Assert::IsFalse(dh::requires_project_snapshot(absent));
        Assert::IsFalse(dh::requires_project_snapshot(revision_only));
        auto present = absent;
        present.package.project_snapshot = SourceSnapshot{};
        Assert::IsTrue(dh::requires_project_snapshot(present));
        Assert::IsFalse(absent.package == present.package);

        present.package.project_snapshot = SourceSnapshot{SourceSnapshotState::Verified, 81, 56, "observed"};
        for (const auto &different : {SourceSnapshot{SourceSnapshotState::Modified, 81, 56, "observed"},
                                      SourceSnapshot{SourceSnapshotState::Verified, 82, 56, "observed"},
                                      SourceSnapshot{SourceSnapshotState::Verified, 81, 57, "observed"},
                                      SourceSnapshot{SourceSnapshotState::Verified, 81, 56, "different"}})
        {
            auto compared = present.package;
            compared.project_snapshot = different;
            Assert::IsFalse(compared == present.package);
        }
    }

    TEST_METHOD(ReportsMissingContextBeforeAnyReadinessInspection)
    {
        const auto file = expect_value(dh::parse(R"(format 2
engine studio { project = "Harbor.uproject" }
pipeline qa { package { name = "build-${changelist}" } }
)"));
        constexpr dh::Capability capabilities[]{dh::Capability::Packaging};
        const dh::EngineAdapter descriptor{"studio", capabilities};
        bool inspected = false;
        const dh::PlanningOptions observations{.inspect = [&](const auto &) {
            inspected = true;
            return dh::Result<std::optional<dh::EnvironmentInspection>>::success(dh::EnvironmentInspection{});
        }};
        expect_failure(
            dh::plan(file, "qa", std::span(&descriptor, 1), dh::HostTarget::Windows, observations));
        Assert::IsFalse(inspected, L"Readiness inspection ran before package name validation");
    }

    TEST_METHOD(PackageNamesUseEachProductAndPublicParameter)
    {
        const auto definition = expect_value(dh::parse(R"(format 2
engine unreal { project = "HarborGame.uproject" }
parameter build_number { type = integer default = 42 }
pipeline drops {
    package { name = "${project}-${platform}-${configuration}-${build_number}" }
    package { role = client target = "MarinaClient" name = "${target}-${role}" }
    package { role = server target = "MarinaServer" }
}
)"));
        const dh::PlanningOptions options{.qualify_build = [](const auto &specification, const auto &) {
            return dh::Result<std::string>::success(specification.target.value());
        }};
        const auto plan =
            expect_value(dh::plan(definition, "drops", adapters, dh::HostTarget::Windows, options));
        Assert::IsTrue(plan.steps()[0].package.name == "HarborGame-Win64-Development-42");
        Assert::IsTrue(plan.steps()[1].package.name == "MarinaClient-Client");
        Assert::IsTrue(plan.steps()[2].package.name == "MarinaServer-Win64-Development");
    }

    TEST_METHOD(PublicationInheritsTheNameOfItsNearestStrictPackage)
    {
        const auto definition = expect_value(dh::parse(R"(format 2
engine studio { project = "HarborGame.uproject" scenes = { harbor = "/Game/Maps/Harbor" } }
store qa { provider = directory path = "qa" }
pipeline drops {
    package { name = "first" scenes = [@harbor] strict = true }
    publish { to = @qa }
    package { name = "${project}-${changelist}" scenes = [@harbor] strict = true }
    publish { to = @qa }
}
)"));
        const dh::PlanningOptions options{.inspect_package_naming = [](const auto &, auto) {
            return dh::Result<dh::PackageNamingEvidence>::success(
                dh::PackageNamingEvidence{.source_changelist = 314});
        }};
        const auto plan =
            expect_value(dh::plan(definition, "drops", adapters, dh::HostTarget::Windows, options));
        Assert::IsTrue(plan.steps()[1].publish->request.logical_name == "first");
        Assert::IsTrue(plan.steps()[3].publish->request.logical_name == "HarborGame-314");
        Assert::IsTrue(plan.steps()[3].publish->package_step == 3);
        Assert::IsTrue(plan.steps()[1].publish->request.planned_build ==
                       plan.steps()[3].publish->request.planned_build);
    }

    TEST_METHOD(SecretStoresUseTheirOwnNamespaceAndBindOnlyTheSelectedStep)
    {
        const auto definition = expect_value(dh::parse(R"(format 2
secret azure_token { store = @release }
secret aws_token { store = @other }
pipeline azure { consume_secret { input = @azure_token } }
pipeline aws { consume_secret { input = @aws_token } }
store release { provider = directory path = "out" }
secret_store release { provider = azure_key_vault }
secret_store other { provider = aws_secrets_manager }
engine unreal { project = "Game.uproject" }
)"));
        const auto plan = expect_value(dh::plan(definition, "aws", adapters, dh::current_host_target()));
        const auto &step = plan.steps().at(0);
        Assert::IsTrue(step.required_capabilities.empty());
        Assert::IsTrue(step.secret->name == "aws_token");
        Assert::IsTrue(step.secret->store == "other");
        Assert::IsTrue(step.secret->provider == dh::SecretProvider::AwsSecretsManager);
    }

    TEST_METHOD(EachPublishCarriesTheNearestStrictPackageIdentity)
    {
        using namespace dh::build;
        const auto file = expect_value(dh::parse(R"(
            format 1
            engine studio { project = "Game.uproject" scenes = { quay = "/Game/Quay" } }
            pipeline qa {
                package { scenes = ["quay"] strict = true }
                publish { to = "qa" }
                package { role = "game" configuration = "development" platform = "windows"
                          scenes = ["quay"] strict = true }
                publish { to = "qa" }
                package { configuration = "shipping" scenes = ["quay"] strict = true }
                validate
                publish { to = "qa" }
            }
            store qa { provider = "directory" path = "qa" })"));
        const auto qualify = [](const BuildSpecification &, const dh::ResolvedPackageOptions &) {
            return dh::Result<std::string>::success("Harbor");
        };
        const auto inspect = [](const dh::WorkflowEnvironment &) {
            return dh::Result<std::optional<dh::EnvironmentInspection>>::success(dh::EnvironmentInspection{});
        };
        const auto planned = expect_value(dh::plan(file, "qa", adapters, dh::HostTarget::Windows,
                                                   {.inspect = inspect, .qualify_build = qualify}));
        const auto &steps = planned.steps();
        Assert::AreEqual(size_t{1}, steps[1].publish->package_step);
        Assert::AreEqual(size_t{3}, steps[3].publish->package_step);
        Assert::AreEqual(size_t{5}, steps[6].publish->package_step);

        const Identity observed{"studio",
                                BuildRole::Game,
                                BuildConfiguration::Development,
                                TargetPlatform::Windows,
                                Architecture::X64,
                                "Harbor",
                                "1"};
        Assert::IsTrue(observed.matches(steps[1].publish->request.planned_build));
        Assert::IsTrue(observed.matches(steps[3].publish->request.planned_build));
        Assert::IsFalse(observed.matches(steps[6].publish->request.planned_build));
        auto wrong_target = observed;
        wrong_target.target = "WrongTarget";
        Assert::IsFalse(wrong_target.matches(steps[3].publish->request.planned_build));
        Assert::IsTrue(steps[6].publish->request.planned_build.configuration == BuildConfiguration::Shipping);
        Assert::IsFalse(steps[4].package.boot.has_value());

        std::vector<size_t> publishes;
        const auto perform = [&](const dh::ResolvedStep &step, size_t index) {
            if (step.publish)
            {
                publishes.push_back(step.publish->package_step);
            }

            return index == 5 ? 7 : 0;
        };
        Assert::AreEqual(7, expect_value(dh::execute_plan(
                                planned, perform, [](const auto &) { return dh::Result<void>::success(); })));
        Assert::IsTrue(publishes == std::vector<size_t>{1, 3});
    }

    TEST_METHOD(ResolvesAndExecutesIndependentPackageSelectionsAcrossResources)
    {
        constexpr std::string_view source = R"(format 1
pipeline qa {
    package { scenes = ["night", "harbor"] boot = "harbor" strict = true }
    package { scenes = ["harbor"] }
    package
}
engine studio { project = "A" scenes = { harbor = "level:1" night = "level:2" } }
)";
        auto definition = expect_value(dh::parse(source));
        const auto a = expect_value(dh::plan(definition, "qa", adapters, dh::HostTarget::Windows));
        definition.engine =
            expect_value(
                dh::parse(
                    R"(format 1 engine studio { project = "B" scenes = { night = "world:b" harbor = "world:a" } })"))
                .engine;
        const auto b = expect_value(dh::plan(definition, "qa", adapters, dh::HostTarget::Windows));
        const auto &first = a.steps().at(0);
        const auto &second = a.steps().at(1);
        Assert::IsTrue(first.required_capabilities ==
                       std::vector{dh::Capability::Packaging, dh::Capability::PackageSceneSelection,
                                   dh::Capability::PackageBootScene, dh::Capability::StrictPackage});
        Assert::IsTrue(first.package.scenes == std::vector<dh::ResolvedScene>{
                                                   {"night", "level:2", {source.find("\"night\"") + 1}},
                                                   {"harbor", "level:1", {source.find("\"harbor\"") + 1}}});
        Assert::IsTrue(first.package.boot->name == "harbor" && first.package.boot->asset_id == "level:1");
        Assert::IsTrue(first.package.strict == true);
        Assert::IsTrue(second.package.scenes.at(0).asset_id == "level:1");
        Assert::IsFalse(second.package.boot.has_value());
        Assert::IsFalse(second.package.strict.has_value());
        Assert::IsTrue(a.steps().at(2).package == dh::ResolvedPackageOptions{});

        std::vector<std::string> received;
        const auto status = expect_value(dh::execute_plan(b, [&](const dh::ResolvedStep &step, size_t index) {
            Assert::IsTrue(step == b.steps().at(index - 1));
            for (const auto &scene : step.package.scenes)
            {
                received.push_back(scene.asset_id);
            }

            if (step.package.boot)
            {
                received.push_back(step.package.boot->asset_id);
            }

            return 0;
        }));
        Assert::AreEqual(0, status);
        Assert::IsTrue(received == std::vector<std::string>{"world:b", "world:a", "world:a", "world:a"});
    }
};
} // namespace tests
