#include "workflow_contract_fixture.hpp"

namespace tests
{
constexpr dh::Capability studio_capabilities[]{
    dh::Capability::AssetValidation,  dh::Capability::Packaging,     dh::Capability::PackageSceneSelection,
    dh::Capability::PackageBootScene, dh::Capability::StrictPackage, dh::Capability::PackageContentPolicy};
constexpr dh::EngineAdapter studio_adapter{"studio", studio_capabilities};
// These tests exercise planning against capabilities declared by the caller.
constexpr dh::Capability unreal_fixture_capabilities[]{
    dh::Capability::EditorBuild, dh::Capability::AssetValidation, dh::Capability::AutomationTests,
    dh::Capability::Compilation, dh::Capability::Packaging};
constexpr dh::EngineAdapter unreal_fixture_adapter{"unreal", unreal_fixture_capabilities};
constexpr dh::EngineAdapter adapters[]{unreal_fixture_adapter, studio_adapter};

dh::Definition qa_definition()
{
    return {{std::string(unreal_fixture_adapter.provider), "Game.uproject"},
            {{"qa", {{{dh::Operation::Validate}, {dh::Operation::Package}}}}}};
}

TEST_CLASS(WorkflowTests)
{
  public:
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
        const dh::EngineAdapter harbor_adapter{unreal_fixture_adapter.provider, capabilities};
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
            Assert::IsTrue(studio.parent->value.name == "engine.default");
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
        Assert::IsTrue(unreal.engine().provider == unreal_fixture_adapter.provider);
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

    TEST_METHOD(UnknownWorkflowFails)
    {
        Assert::ExpectException<std::invalid_argument>(
            [] { dh::plan(qa_definition(), "missing", adapters, dh::HostTarget::Windows); });
    }
};
} // namespace tests
