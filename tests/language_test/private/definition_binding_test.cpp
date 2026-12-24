#include <CppUnitTest.h>
#include <chrono>
#include <fstream>
#include <language/definition_binding.hpp>
#include <limits>
#include <stdexcept>
#include <test_support/result_test/assertions.hpp>
#include <type_traits>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

static_assert(!std::is_convertible_v<dh::content::PolicyId, dh::SceneId>);
static_assert(!std::is_convertible_v<dh::environment::RecipeId, dh::SceneId>);

namespace tests
{
namespace
{
namespace fs = std::filesystem;

struct ModuleFixture
{
    fs::path root =
        fs::temp_directory_path() /
        ("darkhephy-module-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    ~ModuleFixture()
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }

    void write(const fs::path &file, std::string_view text) const
    {
        fs::create_directories((root / file).parent_path());
        std::ofstream stream(root / file, std::ios::binary);
        stream << text;
        Assert::IsTrue(stream.good());
    }
};
} // namespace

using dh::testing::expect_failure;
using dh::testing::expect_value;

TEST_CLASS(LanguageTests)
{
  public:
    TEST_METHOD(ReportsContextualFailureBeforeLaterSyntax)
    {
        const auto result = dh::parse("format 1 engine unreal { unknown = true ! }");
        const auto *error = result.error_if();
        Assert::IsNotNull(error);
        Assert::IsTrue(error->code == dh::ErrorCode::InvalidInput);
        Assert::IsTrue(error->message.find("unknown") != std::string::npos);
    }

    TEST_METHOD(ParsesTypedHttpMetadataAndRejectsSecretInterpolation)
    {
        constexpr std::string_view declaration = R"(format 2
engine unreal { project = "Harbor.uproject" }
parameter build_number { type = integer default = 42 }
secret_store vault { provider = azure_key_vault }
secret upload_token { store = @vault }
store studio { provider = http endpoint = "https://studio.example/drops" method = post
               authorization = @upload_token file_field = "asset"
               body = { project = $project build = $build_number release = true } }
pipeline build_only { build }
)";
        const auto file = expect_value(dh::parse(declaration));
        Assert::IsTrue(file.stores.contains("studio"));
        auto unsafe = std::string(declaration);
        unsafe.replace(unsafe.find("$build_number"), 13, "$upload_token");
        expect_failure(dh::parse(unsafe));
    }

    TEST_METHOD(ParsesUgsEditorBundleAndRejectsUnstableNames)
    {
        const auto definition = [](std::string_view step) {
            return dh::parse("format 2\nengine unreal { project = \"Harbor.uproject\" }\n"
                             "pipeline artists { build { role = editor configuration = development } " +
                             std::string(step) + " }");
        };
        Assert::AreEqual(size_t{2},
                         expect_value(definition("editor_bundle { format = ugs name = \"Harbor-Editor\" }"))
                             .pipelines.at("artists")
                             .steps.size());
        expect_failure(definition("editor_bundle { format = zip }"));
        expect_failure(definition("editor_bundle { name = \"Harbor\" }"));
        expect_failure(definition("editor_bundle { format = ugs name = \"$changelist\" }"));
    }

    TEST_METHOD(PackageNameBindsPublicInputsAndBuildContext)
    {
        const auto file = expect_value(dh::parse(R"(format 2
engine unreal { project = "HarborGame.uproject" }
parameter build_number { type = integer default = 42 }
pipeline drops {
    let suffix = "qa"
    package { name = "${project}-${build_number}-${suffix}" }
}
)"));
        const auto &name = file.pipelines.at("drops").steps.at(0).package.name;
        Assert::IsTrue(name.has_value());
        Assert::IsTrue(name->value.literal == "-42-qa");
        Assert::AreEqual(size_t{1}, name->value.interpolations.size());
        Assert::IsTrue(name->value.interpolations.front().key == dh::BuildContextVariable::Project);
    }

    TEST_METHOD(PackageNameIsOnlyAFormatTwoPackageField)
    {
        expect_failure(dh::parse(R"(format 1
engine unreal { project = "HarborGame.uproject" }
pipeline drops { package { name = "release" } }
)"));
        expect_failure(dh::parse(R"(format 2
engine unreal { project = "HarborGame.uproject" }
pipeline drops { build { name = "release" } }
)"));
    }

    TEST_METHOD(EngineBindingPreservesPortableSteps)
    {
        auto unreal = expect_value(dh::parse(
            R"(format 1 engine unreal { project = "My Game/Game.uproject" } pipeline qa { validate package })"));
        auto studio = expect_value(
            dh::parse(R"(format 1 engine studio { project = "Game" } pipeline qa { validate package })"));
        Assert::IsTrue(studio.engine.provider == "studio");
        Assert::IsTrue(unreal.engine.project == "My Game/Game.uproject");
        const auto &unreal_steps = unreal.pipelines.at("qa").steps;
        const auto &studio_steps = studio.pipelines.at("qa").steps;
        Assert::AreEqual(unreal_steps.size(), studio_steps.size());
        Assert::IsTrue(unreal_steps.at(0).operation == studio_steps.at(0).operation);
        Assert::IsTrue(unreal_steps.at(1).operation == studio_steps.at(1).operation);
    }

    TEST_METHOD(RejectsUnknownEdition)
    {
        expect_failure(dh::parse("format 3 engine unreal { project = \"Game\" }"));
    }

    TEST_METHOD(ParsesFormatTwoTypedValuesAndReferenceLocations)
    {
        constexpr std::string_view source = "\xef\xbb\xbf"
                                            R"(# header comment
format 2
pipeline qa {
    environment = @studio
    build { role = editor configuration = development platform = windows target = "HarborEditor" }
    package { scenes = [@night, @harbor] boot = @harbor strict = true }
    publish { to = @qa }
}
environment studio { extends = @engine.default tool python { version = "3.13.2" } }
engine unreal { project = "HarborGame/HarborGame.uproject"
    scenes = { harbor = "/Game/Maps/Harbor" night = "/Game/Maps/Night" } }
store qa { provider = directory path = "out/\${build}" }
)";
        const auto file = expect_value(dh::parse(source));
        const auto &pipeline = file.pipelines.at("qa");
        const auto &steps = pipeline.steps;
        Assert::IsTrue(file.edition == dh::DefinitionEdition::Format2);
        Assert::IsTrue(pipeline.selected_environment() == "studio");
        Assert::IsTrue(pipeline.environment->source.token == dh::SourceToken::Reference);
        Assert::AreEqual(size_t{7}, pipeline.environment->source.length);
        Assert::AreEqual(source.find("@studio") + 1, pipeline.environment->source.byte);
        Assert::IsTrue(file.environments.at("studio").parent->value.name == "engine.default");
        Assert::IsTrue(steps[0].build.role->value == dh::build::BuildRole::Editor);
        Assert::IsTrue(steps[0].build.role->source.token == dh::SourceToken::Identifier);
        Assert::IsTrue(steps[0].build.configuration->value == dh::build::BuildConfiguration::Development);
        Assert::IsTrue(steps[0].build.platform->value == dh::build::TargetPlatform::Windows);
        Assert::IsTrue(steps[0].build.target->value == "HarborEditor");
        Assert::IsTrue(steps[0].build.target->source.token == dh::SourceToken::String);
        Assert::AreEqual(source.find('[') + 1, steps[1].package.scenes->source.byte);
        Assert::IsTrue(steps[1].package.scenes->value.at(0).value.name == "night");
        Assert::AreEqual(source.find("@night") + 1, steps[1].package.scenes->value.at(0).source.byte);
        Assert::IsTrue(steps[1].package.boot->value.name == "harbor");
        Assert::IsTrue(steps[1].package.strict->value);
        Assert::IsTrue(steps[2].publish_to->value == "qa");
        Assert::IsTrue(file.stores.at("qa").provider.value == "directory");
        Assert::IsTrue(file.stores.at("qa").path.value == "out/${build}");
    }

    TEST_METHOD(BindsVariablesWithinTheirLexicalScopes)
    {
        constexpr std::string_view source = R"(format 2
let text = "\${literal}"
let count = -9223372036854775808
let copy = $count
engine unreal { project = "Game.uproject" }
pipeline qa {
    let selected = $count
    let inherited = $copy
    let count = true
    validate
}
pipeline prod { let selected = $count validate }
)";
        const auto file = expect_value(dh::parse(source, "Build.dh"));
        const auto &copy = file.globals.at("copy");
        const auto &qa = file.pipelines.at("qa").variables;
        const auto &prod = file.pipelines.at("prod").variables;
        Assert::IsTrue(std::get<std::string>(*file.globals.at("text").value) == "${literal}");
        Assert::IsTrue(std::get<std::int64_t>(*copy.value) == (std::numeric_limits<std::int64_t>::min)());
        Assert::IsTrue(std::get<bool>(*qa.at("selected").value));
        Assert::IsTrue(std::get<std::int64_t>(*qa.at("inherited").value) ==
                       (std::numeric_limits<std::int64_t>::min)());
        Assert::IsTrue(std::get<std::int64_t>(*prod.at("selected").value) ==
                       (std::numeric_limits<std::int64_t>::min)());
        Assert::AreEqual(source.find("copy =") + 1, copy.source.span.byte);
        Assert::AreEqual(source.find("$count") + 1, copy.reference->source.span.byte);
        Assert::IsTrue(copy.source.file == "Build.dh");
        Assert::IsTrue(copy.reference->source.file == "Build.dh");
    }

    TEST_METHOD(TypedParametersResolveIntoExistingWorkflowFields)
    {
        constexpr std::string_view source = R"(format 2
parameter flavor { default = $later type = configuration }
parameter count { type = integer default = -9223372036854775808 }
let count_copy = $count
parameter destination { type = store default = @qa }
parameter level { type = scene default = @qa }
parameter recipe { type = environment default = @engine.default }
engine unreal { project = "Game.uproject" scenes = { qa = "/Game/Maps/QA" } }
store qa { provider = directory path = "out/qa" }
pipeline drop {
    environment = $recipe
    package { configuration = $flavor scenes = [$level] boot = $level strict = $enabled }
    publish { to = $destination }
    let enabled = true
}
let later = development
)";
        const auto file = expect_value(dh::parse(source, "Build.dh"));
        const auto &pipeline = file.pipelines.at("drop");
        const auto &package = pipeline.steps.at(0);
        Assert::IsTrue(pipeline.selected_environment() == "engine.default");
        Assert::IsTrue(std::get<std::int64_t>(*file.globals.at("count_copy").value) ==
                       (std::numeric_limits<std::int64_t>::min)());
        Assert::IsTrue(package.build.configuration->value == dh::build::BuildConfiguration::Development);
        Assert::IsTrue(package.package.strict->value);
        Assert::IsTrue(package.package.scenes->value.at(0).value.name == "qa");
        Assert::IsTrue(package.package.boot->value.name == "qa");
        Assert::IsTrue(pipeline.steps.at(1).publish_to->value == "qa");
        Assert::AreEqual(source.find("$destination") + 1, pipeline.steps.at(1).publish_to->source.byte);
    }

    TEST_METHOD(ExternalInputsFollowDeclaredPrecedence)
    {
        using namespace dh;
        constexpr auto source = R"(format 2
parameter flavor { type = configuration source = env("BUILD_FLAVOR") default = development }
parameter target { type = string }
let actual = $target
engine unreal { project = "Game.uproject" }
pipeline sample { build { configuration = $flavor target = $actual } }
)";
        const auto read = [](std::string_view name) -> dh::Result<std::optional<std::string>> {
            return name == "BUILD_FLAVOR" ? dh::Result<std::optional<std::string>>::success("shipping")
                                          : dh::Result<std::optional<std::string>>::success();
        };
        const auto file =
            expect_value(parse(source, {}, {.explicit_values = {{"target", "Harbor"}}, .environment = read}));
        const auto &step = file.pipelines.at("sample").steps.at(0);
        Assert::IsTrue(step.build.configuration->value == build::BuildConfiguration::Shipping);
        Assert::IsTrue(step.build.target->value == "Harbor");
        const auto overridden = expect_value(
            parse(source, {},
                  {.explicit_values = {{"flavor", "debug"}, {"target", "Harbor"}}, .environment = read}));
        Assert::IsTrue(overridden.pipelines.at("sample").steps.at(0).build.configuration->value ==
                       build::BuildConfiguration::Debug);
        expect_failure(parse(source, {}, {.environment = read}));
        expect_failure(
            parse(source, {},
                  {.explicit_values = {{"flavor", "unknown"}, {"target", "Harbor"}}, .environment = read}));
        const auto structural = expect_value(parse(source, {}, {.structural = true}));
        Assert::IsTrue(structural.pipelines.at("sample").steps.at(0).build.target->source.token ==
                       SourceToken::UnboundInput);
    }

    TEST_METHOD(BindsEachModulesPrivateHelperAndReusesCanonicalImports)
    {
        constexpr std::string_view first_source = R"(format 2
export let label = $helper
let helper = "first"
)";
        constexpr std::string_view entry_source = R"(format 2
import "settings/first.dh" as first
import "settings/./first.dh" as repeated
import "settings/second.dh" as second
let from_first = $first.label
let from_repeat = $repeated.label
let from_second = $second.label
let helper = "entry"
engine unreal { project = "Game.uproject" }
)";
        const ModuleFixture fixture;
        const fs::path first = "settings/first.dh";
        const fs::path entry = "Build.dh";
        fixture.write(first, first_source);
        fixture.write("settings/second.dh", R"(format 2 export let label = $helper let helper = "second")");
        fixture.write(entry, entry_source);

        const auto definition = expect_value(dh::parse(entry_source, fixture.root / entry));
        const auto &globals = definition.globals;
        Assert::AreEqual(size_t{2}, definition.modules.size());
        Assert::IsTrue(std::get<std::string>(*globals.at("from_first").value) == "first");
        Assert::IsTrue(std::get<std::string>(*globals.at("from_repeat").value) == "first");
        Assert::IsTrue(std::get<std::string>(*globals.at("from_second").value) == "second");

        const auto &label = definition.modules.at(fs::canonical(fixture.root / first)).at("label");
        Assert::IsTrue(label.exported);
        Assert::AreEqual(first_source.find("label") + 1, label.source.span.byte);
        Assert::AreEqual(first_source.find("$helper") + 1, label.reference->source.span.byte);
        Assert::IsTrue(fs::path(label.source.file).filename() == first.filename());
        Assert::IsTrue(label.reference->source.file == label.source.file);
    }

    TEST_METHOD(ScansInterpolationEscapesInTheSelectedFormat)
    {
        const auto legacy = expect_value(dh::parse(R"(format 1 engine unreal { project = "\\${name}" })"));
        Assert::IsTrue(legacy.engine.project == R"(\${name})");
        const auto explicit_format =
            expect_value(dh::parse(R"(format 2 engine unreal { project = "\\\${name}/$name" })"));
        Assert::IsTrue(explicit_format.engine.project == R"(\${name}/$name)");
        expect_failure(dh::parse(R"(format 1 engine unreal { project = "\${name}" })"));
        expect_failure(dh::parse(R"(format 2 engine unreal { project = "\\${name}" })"));
    }

    TEST_METHOD(InterpolatesPublicScalarsWithoutRescanningText)
    {
        constexpr auto source = R"dh(format 2
parameter first { type = string source = env("TAG") }
parameter second { type = string source = env("TAG") }
parameter number { type = integer default = -9223372036854775808 }
parameter flag { type = boolean default = false }
parameter role { type = role default = server }
parameter config { type = configuration default = debuggame }
parameter platform { type = platform default = windows }
let tag = "${first}${second}"
engine unreal { project = "\\${tag}/\${literal}/${number}/${flag}_${role}_${config}_${platform}" }
)dh";
        size_t reads = 0;
        const auto environment = [&](std::string_view name) -> dh::Result<std::optional<std::string>> {
            Assert::IsTrue(name == "TAG");
            ++reads;
            return dh::Result<std::optional<std::string>>::success("${unknown}$(literal)");
        };
        const auto file = expect_value(
            dh::parse(source, {}, {.explicit_values = {{"second", "${other}"}}, .environment = environment}));
        Assert::AreEqual(size_t{1}, reads);
        Assert::IsTrue(
            file.engine.project ==
            R"(\${unknown}$(literal)${other}/${literal}/-9223372036854775808/false_server_debuggame_windows)");

        reads = 0;
        const auto repeated = expect_value(dh::parse(source, {}, {.environment = environment}));
        Assert::AreEqual(size_t{1}, reads);
        Assert::IsTrue(std::get<std::string>(*repeated.globals.at("tag").value) ==
                       "${unknown}$(literal)${unknown}$(literal)");
    }

    TEST_METHOD(AcceptsPackageSelectionBeforeEngine)
    {
        const auto file = expect_value(dh::parse(R"(format 1
pipeline custom { package { scenes = ["night", "harbor"] strict = true boot = "harbor" } package }
engine unreal { scenes = { harbor = "/Game/Harbor" night = "/Game/Night" } project = "Game.uproject" }
)"));
        Assert::AreEqual(size_t{2}, file.pipelines.at("custom").steps.size());
    }

    TEST_METHOD(ParsesTypedEnvironmentRequirementsAndSelectionWithSources)
    {
        constexpr std::string_view source = R"(format 1
pipeline qa {
    setup
    environment = "studio"
}
environment studio {
    extends = "engine.default"
    tool kit { version = "3.13.2" }
    sdk kit { version = "4294967295.0.2.4" }
}
engine unreal { project = "Game.uproject" }
)";
        const auto file = expect_value(dh::parse(source));
        const auto &pipeline = file.pipelines.at("qa");
        const auto &studio = file.environments.at("studio");
        Assert::IsTrue(pipeline.selected_environment() == "studio");
        Assert::IsTrue(dh::Pipeline{}.selected_environment() == "engine.default");
        Assert::AreEqual(source.find("\"studio\"") + 1, pipeline.environment->source.byte);
        Assert::IsTrue(pipeline.steps.at(0).operation == dh::Operation::Setup);
        Assert::AreEqual(source.find("setup") + 1, pipeline.steps.at(0).source.byte);
        Assert::AreEqual(source.find("studio {") + 1, studio.source.byte);
        Assert::IsTrue(studio.parent->value.name == "engine.default");
        Assert::AreEqual(source.find("\"engine.default\"") + 1, studio.parent->source.byte);
        const auto &tool = studio.requirements.at({dh::environment::RequirementKind::tool, "kit"});
        const auto &sdk = studio.requirements.at({dh::environment::RequirementKind::sdk, "kit"});
        Assert::AreEqual(source.find("kit {") + 1, tool.source.byte);
        Assert::AreEqual(source.find("\"3.13.2\"") + 1, tool.version.source.byte);
        Assert::IsTrue(tool.version.value == dh::environment::Version{3, 13, 2});
        Assert::IsTrue(sdk.version.value == dh::environment::Version{4294967295u, 0, 2, 4});
    }

    TEST_METHOD(ParsesIndependentBuildAndPackageRequests)
    {
        constexpr std::string_view source = R"(format 1
pipeline build {
    build
    build { role = "editor" configuration = "development" }
    package { configuration = "shipping" }
    package { role = "server" configuration = "development" }
}
engine unreal { project = "Game.uproject" }
)";
        const auto file = expect_value(dh::parse(source));
        const auto &steps = file.pipelines.at("build").steps;
        Assert::AreEqual(size_t{4}, steps.size());
        Assert::IsTrue(steps[0].operation == dh::Operation::Build);
        Assert::IsFalse(steps[0].build.role.has_value());
        Assert::IsFalse(steps[0].build.configuration.has_value());
        Assert::IsFalse(steps[0].build.platform.has_value());
        Assert::IsTrue(steps[1].build.role->value == dh::build::BuildRole::Editor);
        Assert::AreEqual(source.find(R"("editor")") + 1, steps[1].build.role->source.byte);
        Assert::IsTrue(steps[1].build.configuration->value == dh::build::BuildConfiguration::Development);
        Assert::IsTrue(steps[2].operation == dh::Operation::Package);
        Assert::IsFalse(steps[2].build.role.has_value());
        Assert::IsTrue(steps[2].build.configuration->value == dh::build::BuildConfiguration::Shipping);
        Assert::IsTrue(steps[3].build.role->value == dh::build::BuildRole::Server);
        Assert::IsTrue(steps[3].build.configuration->value == dh::build::BuildConfiguration::Development);
    }

    TEST_METHOD(RejectsEmptyPipeline)
    {
        expect_failure(dh::parse(R"(format 1 engine unreal { project = "X" } pipeline qa {})"));
    }
};

namespace
{
constexpr std::string_view studio = R"(format 2 engine studio { project = "Studio.project" } )";

template <typename Action> void expect_diagnostic(Action action, std::string_view expected)
{
    expect_failure(action(), expected);
}
} // namespace

TEST_CLASS(LanguageSemanticsTests)
{
  public:
    TEST_METHOD(BindsTypedInputsAndPipelineShadowing)
    {
        const auto definition =
            expect_value(dh::parse(std::string(studio) + R"(
parameter role { type = role default = server }
parameter label { type = string default = "server" }
parameter recipe { type = environment default = @engine.default }
pipeline release { environment = $recipe let role = game build { role = $role target = $label } }
)",
                                   {}, {.explicit_values = {{"role", "editor"}, {"label", "StudioTarget"}}}));
        const auto &pipeline = definition.pipelines.at("release");
        Assert::IsTrue(std::get<dh::build::BuildRole>(*definition.globals.at("role").value) ==
                       dh::build::BuildRole::Editor);
        Assert::IsTrue(pipeline.environment->value == dh::environment::RecipeId{"engine.default"});
        Assert::IsTrue(pipeline.steps[0].build.role->value == dh::build::BuildRole::Game);
        Assert::IsTrue(pipeline.steps[0].build.target->value == "StudioTarget");
    }

    TEST_METHOD(PreservesFirstTypeAndNameFailures)
    {
        expect_diagnostic(
            [] {
                return dh::parse(std::string(studio) +
                                 R"(parameter mode { type = role default = "server" } broken)");
            },
            "expected role, got string");
        expect_diagnostic([] { return dh::parse(std::string(studio) + "let choice = @missing"); },
                          "unknown resource reference '@missing'");
        expect_diagnostic(
            [] {
                return dh::parse(std::string(studio) + "parameter choice { type = role default = $missing }",
                                 {}, {.explicit_values = {{"choice", "editor"}}});
            },
            "unknown variable 'missing'");
    }

    TEST_METHOD(ResolvesCanonicalImportsAndRejectsPathAndVisibilityErrors)
    {
        const ModuleFixture files;
        files.write("entry.dh", "");
        files.write("parts/shared.dh",
                    R"(format 2 let hidden = "Stage" export let label = "Studio${hidden}")");
        const auto entry = files.root / "entry.dh";
        const auto prefix =
            std::string(studio) + R"(import "parts/shared.dh" as one import "parts/./shared.dh" as two )";
        const auto definition =
            expect_value(dh::parse(prefix + R"(let both = "${one.label}/${two.label}")", entry));
        Assert::AreEqual(size_t{1}, definition.modules.size());
        Assert::IsTrue(std::get<std::string>(*definition.globals.at("both").value) ==
                       "StudioStage/StudioStage");
        expect_diagnostic([&] { return dh::parse(prefix + "let leak = $two.hidden", entry); },
                          "variable 'hidden' is private in module 'two'");
        expect_diagnostic(
            [&] { return dh::parse(prefix + R"(import "parts/missing.dh" as missing)", entry); },
            "cannot open module '");
        expect_diagnostic([&] { return dh::parse(prefix + R"(import "parts/shared.dh" as two)", entry); },
                          "duplicate module alias 'two'");
        expect_diagnostic([&] { return dh::parse(prefix + R"(import "/outside.dh" as outside)", entry); },
                          "expected a relative .dh module path");
    }

    TEST_METHOD(RejectsAnAmbiguousResourceAndAcceptsAnExplicitType)
    {
        constexpr std::string_view resources = R"(format 2
engine studio { project = "Studio.project" scenes = { shared = "/Studio/Stage" } }
store shared { provider = directory path = "drops" }
)";
        expect_diagnostic([&] { return dh::parse(std::string(resources) + "let choice = @shared"); },
                          "ambiguous resource initializer '@shared' names scene, store");
        const auto definition = expect_value(
            dh::parse(std::string(resources) + "parameter choice { type = scene default = @shared }"));
        Assert::IsTrue(std::get<dh::ResourceValue>(*definition.globals.at("choice").value).kind ==
                       dh::ValueType::Scene);
    }

    TEST_METHOD(ChecksCyclesSecretsAndProfileStructure)
    {
        expect_diagnostic([] { return dh::parse(std::string(studio) + R"(let a = "${b}" let b = $a)"); },
                          "cyclic variable binding: a -> b -> a");
        expect_diagnostic(
            [] {
                return dh::parse(R"(format 2
secret_store keys { provider = azure_key_vault }
secret token { store = @keys }
engine studio { project = "${token}" }
)");
            },
            "cannot interpolate secret input 'token'");
        expect_diagnostic([] { return dh::parse_host_profile(R"({"schema":1,"schema":1})"); },
                          "duplicate profile field: schema");
        expect_diagnostic(
            [] { return dh::parse_host_profile(R"({"schema":1,"stores":{"qa":{"method":"post"}}})"); },
            "Invalid HTTP publication grant");
    }
};
} // namespace tests
