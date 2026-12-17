#include "../src/language.hpp"
#include "../src/unreal.hpp"
#include "../src/workflow.hpp"
#include <CppUnitTest.h>
#include <algorithm>
#include <stdexcept>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
namespace
{
constexpr dh::Capability studio_capabilities[]{
    dh::Capability::AssetValidation,  dh::Capability::Packaging,     dh::Capability::PackageSceneSelection,
    dh::Capability::PackageBootScene, dh::Capability::StrictPackage, dh::Capability::PackageContentPolicy};
constexpr dh::EngineAdapter studio_adapter{"studio", studio_capabilities};
constexpr dh::EngineAdapter adapters[]{dh::unreal_adapter, studio_adapter};

dh::Definition qa_definition()
{
    return {{std::string(dh::unreal_adapter.provider), "Game.uproject"},
            {{"qa", {{{dh::Operation::Validate}, {dh::Operation::Package}}}}}};
}
} // namespace

TEST_CLASS(WorkflowTests)
{
  public:
    TEST_METHOD(UgsBundleBindsTheWindowsDevelopmentEditorBuild)
    {
        const auto file = dh::parse(R"(format 2
engine unreal { project = "HarborGame/HarborGame.uproject" }
pipeline artists { build { role = editor configuration = development } editor_bundle { format = ugs } }
)");
        const dh::PlanningOptions options{
            .qualify_build =
                [](const auto &spec, const auto &) {
                    return spec.role == dh::build::BuildRole::Editor ? "HarborEditor" : "HarborGame";
                },
            .inspect_editor_source =
                [] {
                    return dh::source_control::EditorSource{
                        8, 6, "//Fixture/Main", {}, {"fixture", 6, "attestation"}, "inputs"};
                }};
        const auto plan = dh::plan(file, "artists", adapters, dh::HostTarget::Windows, options);
        const auto &bundle = plan.steps()[1].editor_bundle.value();
        Assert::AreEqual(size_t{1}, bundle.build_step);
        Assert::IsTrue(bundle.name == "HarborGame-Editor" && bundle.game_target == "HarborGame");
        Assert::IsTrue(plan.steps().front().build->editor_code_changelist == 6);
        dh::validate_bindings(file, dh::HostTarget::Windows);

        auto wrong = file;
        wrong.pipelines.at("artists").steps.front().build.role->value = dh::build::BuildRole::Game;
        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::validate_bindings(wrong, dh::HostTarget::Windows); });
        wrong.pipelines.at("artists").steps.erase(wrong.pipelines.at("artists").steps.begin());
        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::validate_bindings(wrong, dh::HostTarget::Windows); });
    }

    TEST_METHOD(ContainerModesBindIndependentlyOfArchiveAndRequireQualifiedIoStore)
    {
        const auto definition = dh::parse(R"(format 2
engine studio { project = "Harbor.uproject" scenes = { harbor = "/Game/Maps/Harbor" } }
pipeline legacy { package { scenes = [@harbor] strict = true } }
pipeline pak { package { scenes = [@harbor] container = pak } }
pipeline io { package { scenes = [@harbor] strict = true container = iostore archive = zip } }
pipeline inherited { package { scenes = [@harbor] container = project_default } }
)");
        const dh::PlanningOptions options{
            .qualify_build = [](const auto &, const auto &) { return "Harbor"; }};
        const auto legacy = dh::plan(definition, "legacy", adapters, dh::HostTarget::Windows, options);
        const auto pak = dh::plan(definition, "pak", adapters, dh::HostTarget::Windows, options);
        Assert::IsFalse(legacy.steps()[0].package.container.has_value());
        Assert::IsTrue(pak.steps()[0].package.container == dh::PackageContainer::Pak);
        for (const auto *name : {"io", "inherited"})
        {
            Assert::ExpectException<std::invalid_argument>(
                [&] { dh::plan(definition, name, adapters, dh::HostTarget::Windows, options); });
        }

        constexpr dh::Capability capabilities[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage,
            dh::Capability::PackageIoStore};
        const dh::EngineAdapter upgraded{"studio", capabilities};
        const auto io = dh::plan(definition, "io", std::span(&upgraded, 1), dh::HostTarget::Windows, options);
        Assert::IsTrue(io.steps()[0].package.container == dh::PackageContainer::IoStore);
        Assert::IsTrue(io.steps()[0].package.archive == dh::PackageArchive::Zip);
        const auto inherited =
            dh::plan(definition, "inherited", std::span(&upgraded, 1), dh::HostTarget::Windows, options);
        Assert::IsTrue(inherited.steps()[0].package.container == dh::PackageContainer::ProjectDefault);
    }

    TEST_METHOD(ContentPoliciesBindPerPackage)
    {
        const auto definition = dh::parse(R"(format 2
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
)");
        dh::validate_bindings(definition, dh::HostTarget::Windows);
        const dh::PlanningOptions options{
            .qualify_build = [](const auto &, const auto &) { return "Harbor"; }};
        const auto qa = dh::plan(definition, "qa", adapters, dh::HostTarget::Windows, options);
        const auto production =
            dh::plan(definition, "production", adapters, dh::HostTarget::Windows, options);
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
        const auto definition = dh::parse(R"(format 2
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
)");
        dh::require_content_policy_execution_supported(definition, "inspect");
        const auto plan = dh::plan(definition, "inspect", adapters, dh::HostTarget::Windows);
        size_t executed = 0;
        Assert::AreEqual(0, dh::execute_plan(plan, [&](const auto &, size_t) {
                             ++executed;
                             return 0;
                         }));
        Assert::IsTrue(executed == 1);
        dh::require_content_policy_execution_supported(definition, "guarded");
        const auto guarded_plan = dh::plan(definition, "guarded", adapters, dh::HostTarget::Windows);
        Assert::IsTrue(guarded_plan.steps().front().package.content_policy->policy.unlisted_maps ==
                       dh::content::Severity::Block);
        Assert::AreEqual(0, dh::execute_plan(guarded_plan, [&](const auto &, size_t) {
                             ++executed;
                             return 0;
                         }));
        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::require_content_policy_execution_supported(definition, "ordinary"); });
        dh::require_content_policy_execution_supported(definition, "export_zip");
        const auto deliver = dh::plan(definition, "deliver", adapters, dh::HostTarget::Windows);
        Assert::AreEqual(size_t{2}, deliver.steps().back().publish->package_step);
        std::vector<size_t> attempts;
        Assert::AreEqual(1, dh::execute_plan(deliver, [&](const auto &, size_t step) {
                             attempts.push_back(step);
                             return step == 2 ? 1 : 0;
                         }));
        Assert::IsTrue(attempts == std::vector<size_t>{1, 2});
    }

    TEST_METHOD(PackageNamesUseEachProductAndPublicParameter)
    {
        const auto definition = dh::parse(R"(format 2
engine unreal { project = "HarborGame.uproject" }
parameter build_number { type = integer default = 42 }
pipeline drops {
    package { name = "${project}-${platform}-${configuration}-${build_number}" }
    package { role = client target = "MarinaClient" name = "${target}-${role}" }
    package { role = server target = "MarinaServer" }
}
)");
        const dh::PlanningOptions options{.qualify_build = [](const auto &specification, const auto &) {
            return specification.target.value();
        }};
        const auto plan = dh::plan(definition, "drops", adapters, dh::HostTarget::Windows, options);
        Assert::IsTrue(plan.steps()[0].package.name == "HarborGame-Win64-Development-42");
        Assert::IsTrue(plan.steps()[1].package.name == "MarinaClient-Client");
        Assert::IsTrue(plan.steps()[2].package.name == "MarinaServer-Win64-Development");
    }

    TEST_METHOD(HttpPublicationBindsEachArchiveProducer)
    {
        const auto definition = dh::parse(R"(format 2
engine studio { project = "Harbor.uproject" scenes = { harbor = "/Game/Maps/Harbor" } }
store studio_api { provider = http endpoint = "https://studio.example/upload" method = put }
pipeline drops {
    package { name = "first" scenes = [@harbor] strict = true archive = zip }
    publish { to = @studio_api archive = zip }
    package { scenes = [@harbor] strict = true configuration = shipping archive = zip }
    publish { to = @studio_api archive = zip }
}
)");
        const dh::PlanningOptions options{
            .qualify_build = [](const auto &, const auto &) { return "Harbor"; }};
        const auto plan = dh::plan(definition, "drops", adapters, dh::HostTarget::Windows, options);
        const auto &first = *plan.steps()[1].publish;
        const auto &second = *plan.steps()[3].publish;
        Assert::IsTrue(first.http && second.http);
        Assert::IsTrue(first.package_step == 1 && second.package_step == 3);
        Assert::IsTrue(first.request.logical_name == "first");
        Assert::IsTrue(first.request.planned_build.configuration ==
                       dh::build::BuildConfiguration::Development);
        Assert::IsTrue(second.request.planned_build.configuration == dh::build::BuildConfiguration::Shipping);
        Assert::IsTrue(first.request.archive && second.request.archive);
    }

    TEST_METHOD(PublicationInheritsTheNameOfItsNearestStrictPackage)
    {
        const auto definition = dh::parse(R"(format 2
engine studio { project = "HarborGame.uproject" scenes = { harbor = "/Game/Maps/Harbor" } }
store qa { provider = directory path = "qa" }
pipeline drops {
    package { name = "first" scenes = [@harbor] strict = true }
    publish { to = @qa }
    package { name = "${project}-${changelist}" scenes = [@harbor] strict = true }
    publish { to = @qa }
}
)");
        const dh::PlanningOptions options{.inspect_package_naming = [](const auto &, auto) {
            return dh::PackageNamingEvidence{.source_changelist = 314};
        }};
        const auto plan = dh::plan(definition, "drops", adapters, dh::HostTarget::Windows, options);
        Assert::IsTrue(plan.steps()[1].publish->request.logical_name == "first");
        Assert::IsTrue(plan.steps()[3].publish->request.logical_name == "HarborGame-314");
        Assert::IsTrue(plan.steps()[3].publish->package_step == 3);
        Assert::IsTrue(plan.steps()[1].publish->request.planned_build ==
                       plan.steps()[3].publish->request.planned_build);
    }

    TEST_METHOD(SecretStoresUseTheirOwnNamespaceAndBindOnlyTheSelectedStep)
    {
        const auto definition = dh::parse(R"(format 2
secret azure_token { store = @release }
secret aws_token { store = @other }
pipeline azure { consume_secret { input = @azure_token } }
pipeline aws { consume_secret { input = @aws_token } }
store release { provider = directory path = "out" }
secret_store release { provider = azure_key_vault }
secret_store other { provider = aws_secrets_manager }
engine unreal { project = "Game.uproject" }
)");
        const auto plan = dh::plan(definition, "aws", adapters, dh::current_host_target());
        const auto &step = plan.steps().at(0);
        Assert::IsTrue(step.required_capabilities.empty());
        Assert::IsTrue(step.secret->name == "aws_token");
        Assert::IsTrue(step.secret->store == "other");
        Assert::IsTrue(step.secret->provider == dh::SecretProvider::AwsSecretsManager);
    }

    TEST_METHOD(PreflightBuildsValidatesAndTestsInOrder)
    {
        const std::vector<dh::ResolvedStep> expected{
            {dh::Operation::BuildEditor,
             {dh::Capability::EditorBuild},
             {},
             {},
             dh::ResolvedBuild{{dh::build::BuildOperation::Build, dh::build::BuildRole::Editor,
                                dh::build::BuildConfiguration::Development,
                                dh::build::TargetPlatform::Linux}}},
            {dh::Operation::Validate, {dh::Capability::AssetValidation}},
            {dh::Operation::Test, {dh::Capability::AutomationTests}}};
        const auto preview =
            dh::plan(qa_definition(), dh::preflight_workflow, adapters, dh::HostTarget::Linux);
        Assert::IsTrue(preview.steps() == expected);
        Assert::IsTrue(preview.host() == dh::HostTarget::Linux);
    }

    TEST_METHOD(BuiltInBuildResolvesDefaultAndPreservesCustomPipeline)
    {
        using namespace dh::build;
        auto file = qa_definition();
        const auto qualify = [](const BuildSpecification &spec, const dh::ResolvedPackageOptions &) {
            Assert::IsTrue(spec == BuildSpecification{BuildOperation::Build, BuildRole::Game,
                                                      BuildConfiguration::Development,
                                                      TargetPlatform::Windows});
            return "CustomGame";
        };
        const auto inspect = [](const auto &) { return dh::EnvironmentInspection{}; };
        const auto plan = dh::plan(file, "build", adapters, dh::HostTarget::Windows,
                                   {.inspect = inspect, .qualify_build = qualify});
        Assert::AreEqual(size_t{1}, plan.steps().size());
        Assert::IsTrue(plan.steps().front().build->target == "CustomGame");
        bool verified = false;
        const auto status = dh::execute_plan(
            plan,
            [&](const auto &step, size_t index) {
                Assert::IsTrue(verified && step.operation == dh::Operation::Build);
                Assert::AreEqual(size_t{1}, index);
                return 19;
            },
            [&](const auto &) { verified = true; });
        Assert::AreEqual(19, status);

        file.pipelines.emplace("build", dh::Pipeline{{{dh::Operation::Validate}}});
        const auto custom = dh::plan(file, "build", adapters, dh::HostTarget::Windows);
        Assert::IsTrue(custom.steps().front().operation == dh::Operation::Validate);
    }

    TEST_METHOD(HarborEditionsResolveTheSameWorkflow)
    {
        using namespace dh::build;
        constexpr dh::Capability capabilities[]{
            dh::Capability::Compilation,           dh::Capability::Packaging,
            dh::Capability::PackageSceneSelection, dh::Capability::PackageBootScene,
            dh::Capability::StrictPackage,         dh::Capability::PackageContentPolicy};
        const dh::EngineAdapter harbor_adapter{dh::unreal_provider, capabilities};
        constexpr std::string_view resources = R"(
engine unreal {
    project = "HarborGame/HarborGame.uproject"
    scenes = { harbor = "/Game/Maps/Harbor" night = "/Game/Maps/Night" }
})";
        constexpr std::string_view examples[]{
            R"(format 1
pipeline qa_drop {
    environment = "studio"
    build { role = "editor" }
    package { role = "game" configuration = "development" target = "HarborGame"
        scenes = ["night", "harbor"] boot = "harbor" strict = true }
    publish { to = "qa" }
}
environment studio { extends = "engine.default" tool python { version = "3.13.2" } }
store qa { provider = "directory" path = "artifacts/qa" })",
            R"(format 2
pipeline qa_drop {
    environment = @studio
    build { role = editor }
    package { role = game configuration = development target = "HarborGame"
        scenes = [@night, @harbor] boot = @harbor strict = true }
    publish { to = @qa }
}
environment studio { extends = @engine.default tool python { version = "3.13.2" } }
store qa { provider = directory path = "artifacts/qa" })",
            R"(format 2
parameter flavor { type = configuration default = $fallback }
parameter destination { type = store default = @qa }
parameter first_scene { type = scene default = @night }
parameter studio_recipe { type = environment default = @studio }
parameter pin { type = string default = "3.13.2" }
let fallback = development
let base = @engine.default
let output = "artifacts/qa"
pipeline qa_drop {
    environment = $studio_recipe
    build { role = $editor_role }
    package { role = game configuration = $flavor target = $target
        scenes = [$first_scene, $second_scene] boot = $second_scene strict = $verify }
    publish { to = $destination }
    let target = "HarborGame"
    let verify = true
    let second_scene = @harbor
    let editor_role = editor
}
environment studio { extends = $base tool python { version = $pin } }
store qa { provider = directory path = $output })"};
        for (const auto example : examples)
        {
            const auto file = dh::parse(std::string(example) + std::string(resources));
            const auto qualify = [](const BuildSpecification &spec, const dh::ResolvedPackageOptions &) {
                return spec.target.value_or("HarborEditor");
            };
            const auto plan = dh::plan(file, "qa_drop", std::span(&harbor_adapter, 1),
                                       dh::HostTarget::Windows, {.qualify_build = qualify});
            const auto &steps = plan.steps();
            Assert::IsTrue(plan.engine().project == "HarborGame/HarborGame.uproject");
            Assert::IsTrue(plan.environment().recipe == "studio");
            const auto &studio = file.environments.at("studio");
            Assert::IsTrue(studio.parent->value.name == dh::engine_default_environment);
            Assert::IsTrue(
                studio.requirements.at({dh::environment::RequirementKind::tool, "python"}).version.value ==
                dh::environment::Version{3, 13, 2});
            Assert::AreEqual(size_t{3}, steps.size());
            Assert::IsTrue(steps[0].build->specification ==
                           BuildSpecification{BuildOperation::Build, BuildRole::Editor,
                                              BuildConfiguration::Development, TargetPlatform::Windows});
            Assert::IsTrue(steps[1].build->specification ==
                           BuildSpecification{BuildOperation::Package, BuildRole::Game,
                                              BuildConfiguration::Development, TargetPlatform::Windows,
                                              "HarborGame"});
            Assert::IsTrue(steps[1].build->target == "HarborGame");
            const auto &package = steps[1].package;
            Assert::IsTrue(package.strict.value_or(false));
            Assert::AreEqual(size_t{2}, package.scenes.size());
            Assert::IsTrue(package.scenes[0].name == "night" &&
                           package.scenes[0].asset_id == "/Game/Maps/Night");
            Assert::IsTrue(package.scenes[1].name == "harbor" &&
                           package.scenes[1].asset_id == "/Game/Maps/Harbor");
            Assert::IsTrue(package.boot->name == "harbor");
            Assert::IsTrue(steps[2].publish->request.store == "qa" &&
                           steps[2].publish->path == "artifacts/qa");
            Assert::AreEqual(size_t{2}, steps[2].publish->package_step);
            Assert::IsTrue(steps[2].publish->request.planned_build == steps[1].build->identity("unreal"));
            Assert::IsTrue(
                steps[2].publish->request.product ==
                dh::artifacts::ProductDescriptor{dh::artifacts::GamePackage{dh::build::BuildRole::Game}});
        }
    }

    TEST_METHOD(FormatTwoReportsEveryKindFoundAtTheReference)
    {
        const std::string source = R"(format 2
pipeline qa { package { scenes = [@shared] } }
pipeline shared { validate }
store shared { provider = directory path = "artifacts" }
environment shared {}
engine unreal { project = "Game.uproject" scenes = { harbor = "/Game/Maps/Harbor" } }
)";
        const auto expected = "byte " + std::to_string(source.find("@shared") + 1) +
                              ": expected a scene reference, but 'shared' is declared as store, environment, "
                              "pipeline; available scenes: @harbor";
        try
        {
            dh::validate_bindings(dh::parse(source), dh::HostTarget::Windows);
        }
        catch (const std::invalid_argument &error)
        {
            Assert::AreEqual(expected.c_str(), error.what());
            return;
        }

        Assert::Fail(L"Expected the wrong-kind scene reference to fail");
    }

    TEST_METHOD(BuildBindingsUseTheSuppliedHost)
    {
        const auto file = dh::parse(
            R"(format 1 engine unreal { project = "Game.uproject" }
               pipeline qa { build { platform = "macos" } package { platform = "macos" } })");
        dh::validate_bindings(file, dh::HostTarget::MacOS);
        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::validate_bindings(file, dh::HostTarget::Linux); });
    }

    TEST_METHOD(BuildSpecificationsStopPlanningBeforeEnvironmentInspection)
    {
        const auto file = dh::parse(
            R"(format 1 engine unreal { project = "Game.uproject" }
               pipeline qa { setup validate package { role = "server" } })");
        bool inspected = false;
        const auto inspect =
            [&](const dh::WorkflowEnvironment &) -> std::optional<dh::EnvironmentInspection> {
            inspected = true;
            return std::nullopt;
        };
        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::plan(file, "qa", adapters, dh::current_host_target(), {.inspect = inspect}); });
        Assert::IsFalse(inspected);
    }

    TEST_METHOD(PassesOrderedQualifiedStepsAndExactSpecsToEnvironmentInspection)
    {
        using namespace dh::build;
        const auto file = dh::parse(
            R"(format 1 engine unreal { project = "Game.uproject" }
               pipeline qa { setup build { role = "client" configuration = "test" }
               package { role = "server" configuration = "shipping" } package })");
        const std::vector expected{BuildSpecification{BuildOperation::Build, BuildRole::Client,
                                                      BuildConfiguration::Test, TargetPlatform::MacOS},
                                   BuildSpecification{BuildOperation::Package, BuildRole::Server,
                                                      BuildConfiguration::Shipping, TargetPlatform::MacOS}};
        std::vector<BuildSpecification> qualified;
        const auto qualify = [&](const BuildSpecification &spec, const dh::ResolvedPackageOptions &) {
            qualified.push_back(spec);
            return spec.role == BuildRole::Client ? "ClientTarget" : "ServerTarget";
        };
        const auto inspect = [&](const dh::WorkflowEnvironment &workflow) {
            Assert::IsTrue(workflow.setup);
            Assert::IsTrue(workflow.host == dh::HostTarget::MacOS);
            Assert::IsTrue(qualified == expected);
            Assert::AreEqual(size_t{4}, workflow.steps.size());
            Assert::IsTrue(workflow.steps[1].build->specification == expected[0]);
            Assert::IsTrue(workflow.steps[2].build->specification == expected[1]);
            Assert::IsTrue(workflow.steps[3].build->specification.role == BuildRole::Game);
            Assert::IsTrue(workflow.steps[3].build->specification.configuration ==
                           BuildConfiguration::Development);
            return dh::EnvironmentInspection{};
        };
        const auto plan = dh::plan(file, "qa", adapters, dh::HostTarget::MacOS,
                                   {.inspect = inspect, .qualify_build = qualify});
        Assert::IsTrue(plan.steps()[1].build->target == "ClientTarget");
        Assert::IsTrue(plan.steps()[2].build->target == "ServerTarget");
        bool verified = false;
        std::vector<size_t> executed;
        Assert::AreEqual(19, dh::execute_plan(
                                 plan,
                                 [&](const auto &step, size_t index) {
                                     Assert::IsTrue(verified);
                                     executed.push_back(index);
                                     return step.operation == dh::Operation::Package ? 19 : 0;
                                 },
                                 [&](const auto &) { verified = true; }));
        Assert::IsTrue(executed == std::vector<size_t>{2, 3});
    }

    TEST_METHOD(EachPublishCarriesTheNearestStrictPackageIdentity)
    {
        using namespace dh::build;
        const auto file = dh::parse(R"(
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
            store qa { provider = "directory" path = "qa" })");
        const auto qualify = [](const BuildSpecification &, const dh::ResolvedPackageOptions &) {
            return "Harbor";
        };
        const auto inspect = [](const dh::WorkflowEnvironment &) { return dh::EnvironmentInspection{}; };
        const auto planned = dh::plan(file, "qa", adapters, dh::HostTarget::Windows,
                                      {.inspect = inspect, .qualify_build = qualify});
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
        Assert::AreEqual(7, dh::execute_plan(planned, perform, [](const auto &) {}));
        Assert::IsTrue(publishes == std::vector<size_t>{1, 3});
    }

    TEST_METHOD(ChangingOnlyEngineResourcePreservesPortableStepsAndExecutionOrder)
    {
        auto file = qa_definition();
        const auto unreal = dh::plan(file, "qa", adapters, dh::HostTarget::Windows);
        file.engine = {"studio", "Game"};
        const auto studio = dh::plan(file, "qa", adapters, dh::HostTarget::Windows);

        const std::vector<dh::ResolvedStep> expected{
            {dh::Operation::Validate, {dh::Capability::AssetValidation}},
            {dh::Operation::Package,
             {dh::Capability::Packaging},
             {},
             {},
             dh::ResolvedBuild{{dh::build::BuildOperation::Package, dh::build::BuildRole::Game,
                                dh::build::BuildConfiguration::Development,
                                dh::build::TargetPlatform::Windows}}}};
        Assert::IsTrue(unreal.engine().provider == dh::unreal_adapter.provider);
        Assert::IsTrue(studio.engine().provider == studio_adapter.provider);
        Assert::IsTrue(unreal.steps() == expected);
        Assert::IsTrue(studio.steps() == unreal.steps());
        std::vector<dh::ResolvedStep> executed;
        const auto status = dh::execute_plan(studio, [&](const dh::ResolvedStep &step, size_t index) {
            Assert::AreEqual(executed.size() + 1, index);
            executed.push_back(step);
            return 0;
        });
        Assert::AreEqual(0, status);
        Assert::IsTrue(executed == studio.steps());
    }

    TEST_METHOD(MissingLaterCapabilityPreventsAnyOperation)
    {
        auto file = qa_definition();
        file.engine = {"studio", "Game"};
        file.pipelines.at("qa").steps.push_back({dh::Operation::Test});

        size_t started = 0;
        std::string diagnostic;
        try
        {
            const auto resolved = dh::plan(file, "qa", adapters, dh::HostTarget::Windows);
            dh::execute_plan(resolved, [&](const dh::ResolvedStep &, size_t) {
                ++started;
                return 0;
            });
        }
        catch (const std::invalid_argument &error)
        {
            diagnostic = error.what();
        }

        Assert::IsTrue(diagnostic ==
                       "Engine provider studio cannot perform test: missing capability automation_tests");
        Assert::AreEqual(size_t{0}, started);
    }

    TEST_METHOD(EnvironmentBindingsAcceptCompatibleInheritedPinsAndGuardUninspectedExecution)
    {
        const auto file = dh::parse(R"(format 1
pipeline default_qa { environment = "engine.default" validate }
pipeline custom_qa { environment = "child" validate }
pipeline prepare { setup }
environment child { extends = "parent" tool kit { version = "3.1.0" } }
environment parent { extends = "engine.default" tool kit { version = "3.1" } }
engine unreal { project = "Game.uproject" }
)");
        dh::validate_bindings(file);
        const auto legacy = dh::plan(file, "default_qa", adapters, dh::HostTarget::Windows);
        Assert::IsTrue(legacy.steps().at(0).operation == dh::Operation::Validate);
        for (const auto name : {"custom_qa", "prepare"})
        {
            const auto preview = dh::plan(file, name, adapters, dh::HostTarget::Windows);
            Assert::IsTrue(preview.environment().status == dh::EnvironmentPlanStatus::Uninspected);
            size_t started = 0;
            Assert::ExpectException<std::invalid_argument>([&] {
                dh::execute_plan(preview, [&](const dh::ResolvedStep &, size_t) {
                    ++started;
                    return 0;
                });
            });
            Assert::AreEqual(size_t{0}, started);
        }

        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::plan(file, "setup", adapters, dh::HostTarget::Windows); });
    }

    TEST_METHOD(PreparationRequiresSetupAndOnlyDefersMissingDependencies)
    {
        using enum dh::environment::RequirementKind;
        using enum dh::environment::ObservationState;
        const auto file = dh::parse(R"(format 1
engine unreal { project = "Game.uproject" }
environment studio { }
pipeline check_studio { environment = "studio" validate }
pipeline setup_studio { environment = "studio" setup }
)");
        const dh::environment::Version version{1, 2};
        const auto required = dh::environment::VersionConstraint::exact(version);
        const auto inspect = [&](const dh::WorkflowEnvironment &selected) {
            Assert::IsTrue(selected.recipe == "studio");
            return dh::EnvironmentInspection{
                {{{sdk, "missing"}, dh::environment::inspect(required, {missing, {}, "Missing"}), false},
                 {{tool, "installed"},
                  dh::environment::inspect(required, {present, version, "Installed"}),
                  false}},
                {}};
        };

        size_t preparation_requests = 0;
        const auto prepare = [&](const dh::DependencyInspection &dependency) -> dh::provisioning::Preview {
            Assert::IsTrue(dependency.id.name == "missing");
            ++preparation_requests;
            return dh::provisioning::Action{
                dependency.id, version, "stage", "active", dh::provisioning::Provider::StagedDirectory, {}};
        };

        const auto blocked = dh::plan(file, "check_studio", adapters, dh::HostTarget::Windows,
                                      {.inspect = inspect, .find_preparation = prepare});
        Assert::IsTrue(blocked.environment().status == dh::EnvironmentPlanStatus::Blocked);
        Assert::IsTrue(blocked.environment().actions.empty());
        Assert::AreEqual(size_t{0}, preparation_requests);

        const auto preparable = dh::plan(file, "setup_studio", adapters, dh::HostTarget::Windows,
                                         {.inspect = inspect, .find_preparation = prepare});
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
        const auto file = dh::parse(R"(format 1
engine studio { project = "Game.uproject" scenes = { harbor = "/Game/Harbor" } }
store qa { provider = "directory" path = "out" }
pipeline qa {
    setup
    validate
    package { scenes = ["harbor"] strict = true }
    publish { to = "qa" }
}
)");
        const auto resolved = dh::plan(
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

                     return evidence;
                 },
             .find_machine_installation =
                 [](MachineComponent selected, const environment::VersionConstraint &) {
                     if (selected == MachineComponent::NetFxSdk)
                     {
                         return MachineInstallAction{
                             "developer-pack",
                             {{managed_install_revision, MachinePlatform::Win64, selected},
                              netfx_developer_pack_version,
                              {"developer-pack.exe", {}},
                              {"/install", "/quiet", "/norestart"}},
                             {}};
                     }

                     return MachineInstallAction{
                         std::string(component_name(selected)),
                         {{managed_install_revision, MachinePlatform::Win64, selected},
                          {14, 51},
                          {"pinned.exe", {}},
                          {"/quiet"}},
                         {}};
                 }});
        Assert::IsTrue(resolved.environment().status == EnvironmentPlanStatus::Preparable);
        const auto &installs = resolved.environment().machine_installs;
        Assert::AreEqual(size_t{3}, installs.size());
        Assert::IsTrue(installs[0].install.shares_installer_with(installs[2].install));
        Assert::IsFalse(installs[0].install.shares_installer_with(installs[1].install));
        Assert::IsTrue(resolved.steps().back().publish.has_value());
        bool started = false;
        bool verified = false;
        Assert::ExpectException<std::invalid_argument>([&] {
            dh::execute_plan(
                resolved,
                [&](const ResolvedStep &, size_t) {
                    started = true;
                    return 0;
                },
                [&](const EnvironmentPlan &) { verified = true; });
        });
        Assert::IsFalse(started);
        Assert::IsFalse(verified);
    }

    TEST_METHOD(ExecutesEnvironmentBeforeDependentOperationsAndKeepsStepNumbers)
    {
        const auto file = dh::parse(R"(format 1
engine unreal { project = "Game.uproject" }
environment studio {}
pipeline qa { environment = "studio" setup validate package }
)");
        const auto resolved = dh::plan(
            file, "qa", adapters, dh::HostTarget::Windows,
            {.inspect = [](const dh::WorkflowEnvironment &) { return dh::EnvironmentInspection{}; }});
        bool verified = false;
        std::vector<size_t> started;
        const auto perform = [&](const dh::ResolvedStep &, size_t step) {
            Assert::IsTrue(verified);
            started.push_back(step);
            return 0;
        };
        Assert::ExpectException<std::runtime_error>([&] {
            dh::execute_plan(resolved, perform,
                             [](const dh::EnvironmentPlan &) { throw std::runtime_error("Run cancelled"); });
        });
        Assert::IsTrue(started.empty());
        Assert::AreEqual(0, dh::execute_plan(resolved, perform, [&](const dh::EnvironmentPlan &environment) {
                             Assert::IsTrue(environment.recipe == "studio");
                             verified = true;
                         }));
        Assert::IsTrue(started == std::vector<size_t>{2, 3});
    }

    TEST_METHOD(UnknownWorkflowFails)
    {
        Assert::ExpectException<std::invalid_argument>(
            [] { dh::plan(qa_definition(), "missing", adapters, dh::HostTarget::Windows); });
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
        auto definition = dh::parse(source);
        const auto a = dh::plan(definition, "qa", adapters, dh::HostTarget::Windows);
        definition.engine =
            dh::parse(
                R"(format 1 engine studio { project = "B" scenes = { night = "world:b" harbor = "world:a" } })")
                .engine;
        const auto b = dh::plan(definition, "qa", adapters, dh::HostTarget::Windows);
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
        const auto status = dh::execute_plan(b, [&](const dh::ResolvedStep &step, size_t index) {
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
        });
        Assert::AreEqual(0, status);
        Assert::IsTrue(received == std::vector<std::string>{"world:b", "world:a", "world:a", "world:a"});
    }
};
} // namespace tests
