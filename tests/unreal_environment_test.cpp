#include "../src/language.hpp"
#include "../src/unreal.hpp"
#include "../src/unreal_environment.hpp"
#include <CppUnitTest.h>
#include <chrono>
#include <fstream>
#include <stdexcept>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
namespace
{
using dh::Capability;
using dh::UnrealBuildIdentity;
using dh::UnrealDistribution;
using dh::UnrealEnvironmentPlatform;
using dh::environment::RecipeId;
using dh::environment::RequirementId;
using dh::environment::RequirementKind;
using dh::environment::ResolvedEnvironment;
using dh::environment::Version;
using dh::environment::VersionConstraint;

constexpr auto launcher = UnrealDistribution::EpicLauncher;
constexpr auto win64 = UnrealEnvironmentPlatform::Win64;
constexpr UnrealBuildIdentity ue58{launcher, {5, 8, 4}, 58902052, "55116800"};
const RequirementId compiler{RequirementKind::tool, "msvc"};
const RequirementId sdk{RequirementKind::sdk, "windows_sdk"};
const RequirementId editor{RequirementKind::tool, "unreal_editor"};
const RequirementId automation_tool{RequirementKind::tool, "unreal_automation_tool"};
const RequirementId dotnet{RequirementKind::tool, "unreal_dotnet"};
const RequirementId pak{RequirementKind::tool, "unreal_pak"};
namespace fs = std::filesystem;

struct ProbeFixture
{
    fs::path root = fs::temp_directory_path() /
                    ("darkhephy-unreal-probe-" +
                     std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    ~ProbeFixture()
    {
        std::error_code error;
        fs::remove_all(root, error);
    }

    void write(const fs::path &path) const
    {
        fs::create_directories(path.parent_path());
        std::ofstream stream(path);
        stream << "probe fixture";
    }
};
} // namespace

TEST_CLASS(UnrealEnvironmentTests)
{
  public:
    TEST_METHOD(ResolvesExactAuditedWin64BuildAndToolchainPins)
    {
        struct Case
        {
            UnrealBuildIdentity build;
            Version compiler_family;
            VersionConstraint dotnet_bundle;
        };

        const auto dotnet6 = VersionConstraint::exact({6, 0, 302});
        const auto dotnet8 = VersionConstraint::exact({8, 0, 300});
        const Case cases[]{
            {{launcher, {5, 3, 2}, 29314046, "27405482"}, {14, 36, 32532}, dotnet6},
            {{launcher, {5, 4, 4}, 35576357, "33043543"}, {14, 38, 33130}, dotnet6},
            {{launcher, {5, 5, 4}, 40574608, "37670630"}, {14, 52, 36815}, dotnet8},
            {{launcher, {5, 6, 1}, 44394996, "43139311"}, {14, 52, 36815}, dotnet8},
            {{launcher, {5, 7, 4}, 51494982, "47537391"},
             {14, 44, 35207},
             VersionConstraint::exact({8, 0, 412})},
            {ue58, {14, 50, 35717}, {}},
            {{launcher, {5, 9, 0}, 61469031, "61469031"},
             {14, 50, 35717},
             VersionConstraint::exact({10, 0, 203})},
        };
        constexpr Capability capabilities[]{Capability::Packaging, Capability::PackageSceneSelection,
                                            Capability::PackageBootScene, Capability::StrictPackage};
        const auto sdk_pin = VersionConstraint::exact({10, 0, 26100, 0});
        for (const auto &test : cases)
        {
            const auto result = dh::resolve_unreal_environment(test.build, win64, win64, capabilities);
            Assert::AreEqual(2u, result.recipe_version);
            const auto &requirements = std::get<ResolvedEnvironment>(result.requirements);
            Assert::AreEqual(size_t{6}, requirements.size());
            Assert::IsTrue(requirements.at(compiler).versions ==
                           VersionConstraint::exact(test.compiler_family));
            Assert::IsTrue(requirements.at(sdk).versions == sdk_pin);
            Assert::IsTrue(requirements.at(dotnet).versions == test.dotnet_bundle);
            Assert::IsTrue(requirements.contains(editor) && requirements.contains(automation_tool) &&
                           requirements.contains(pak));
        }
    }

    TEST_METHOD(WorkflowInspectionComposesOnlySelectedCapabilitiesAndInheritedRequirements)
    {
        const auto definition = dh::parse(
            "format 1\nengine unreal { project = \"Game.uproject\" }\n"
            "environment studio { extends = \"engine.default\" sdk studio_sdk { version = \"2\" } }\n"
            "environment inherited { extends = \"studio\" tool compiler { version = \"3\" } }\n"
            "pipeline inspect { environment = \"inherited\" setup validate test validate }\n"
            "pipeline elsewhere { package }\n");
        const auto plan =
            dh::plan(definition, "inspect", std::span(&dh::unreal_adapter, 1), dh::HostTarget::Windows);
        const auto selected = plan.environment_selection();
        Assert::IsTrue(selected.recipe == "inherited");
        Assert::IsTrue(selected.capabilities ==
                       std::vector{Capability::AssetValidation, Capability::AutomationTests});
        const auto result = dh::resolve_unreal_environment(
            ue58, win64, win64, selected.capabilities, dh::environment_recipes(definition), selected.recipe);
        const auto &requirements = std::get<ResolvedEnvironment>(result.requirements);
        Assert::AreEqual(size_t{5}, requirements.size());
        Assert::IsTrue(requirements.contains(editor) && requirements.contains(automation_tool) &&
                       requirements.contains(dotnet));
        Assert::IsTrue(requirements.contains({RequirementKind::sdk, "studio_sdk"}));
        Assert::IsTrue(requirements.contains({RequirementKind::tool, "compiler"}));
    }

    TEST_METHOD(ValidationRequiresEachLaunchToolWithoutTheDotnetSdk)
    {
        using dh::environment::InspectionState;
        constexpr Capability capabilities[]{Capability::AssetValidation};
        const auto resolution = dh::resolve_unreal_environment(
            dh::qualified_unreal_identity(dh::QualifiedUnrealBuild::ue53), win64, win64, capabilities);
        const auto &requirements = std::get<ResolvedEnvironment>(resolution.requirements);
        Assert::IsTrue(resolution.dotnet_scope == dh::UnrealDotnetScope::Host);
        Assert::IsTrue(requirements.at(dotnet).versions == VersionConstraint{});

        ProbeFixture fixture;
        const std::pair<RequirementId, fs::path> tools[]{
            {editor, fixture.root / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"},
            {automation_tool, fixture.root / "Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll"},
            {dotnet, fixture.root / "Engine/Binaries/ThirdParty/DotNet/6.0.302/windows/dotnet.exe"},
        };
        const auto inspect = [&](const RequirementId &id) {
            const auto &required = requirements.at(id).versions;
            return dh::environment::inspect(
                       required,
                       dh::observe_unreal_requirement(fixture.root, id, required, resolution.dotnet_scope))
                .state;
        };
        for (const auto &[id, path] : tools)
        {
            Assert::IsTrue(inspect(id) == InspectionState::missing);
            fixture.write(path);
            Assert::IsTrue(inspect(id) == InspectionState::satisfied);
        }

        Assert::IsTrue(dh::locate(fixture.root, dh::HostTarget::Windows).dotnet == tools[2].second);
        for (const auto &[id, path] : tools)
        {
            fs::remove(path);
            Assert::IsTrue(inspect(id) == InspectionState::missing);
            Assert::ExpectException<std::runtime_error>(
                [&] { dh::locate(fixture.root, dh::HostTarget::Windows); });
            fixture.write(path);
        }
    }

    TEST_METHOD(BundledDotnetProbeReadsInstalledSdkVersionWithoutRunningIt)
    {
        using dh::environment::InspectionState;
        ProbeFixture fixture;
        const auto host = fixture.root / "Engine/Binaries/ThirdParty/DotNet/10.0/win-x64";
        const auto sdk_directory = host / "sdk/10.0.203";
        fs::create_directories(sdk_directory);
        const auto payload = sdk_directory / "dotnet.dll";
        constexpr Version expected{10, 0, 203};
        const auto required = VersionConstraint::exact(expected);
        const auto inspect = [&] {
            return dh::environment::inspect(required,
                                            dh::observe_unreal_requirement(fixture.root, dotnet, required));
        };
        std::ofstream(host / "dotnet.exe") << "sample host";
        Assert::IsTrue(inspect().state == InspectionState::missing);
        std::ofstream(payload) << "sample sdk";
        const auto satisfied = inspect();
        Assert::IsTrue(satisfied.state == InspectionState::satisfied &&
                       satisfied.detected.version == expected);
        const auto wrong = VersionConstraint::exact({10, 0, 204});
        Assert::IsTrue(
            dh::environment::inspect(wrong, dh::observe_unreal_requirement(fixture.root, dotnet, wrong))
                .state == InspectionState::incompatible);
        fs::create_directories(host / "sdk/10.0.204");
        std::ofstream(host / "sdk/10.0.204/dotnet.dll") << "second sdk";
        Assert::IsTrue(inspect().state == InspectionState::undetectable);
    }

    TEST_METHOD(ScopesRequirementsToWorkflowCapabilities)
    {
        for (const auto capability : {Capability::AssetValidation, Capability::AutomationTests})
        {
            const auto result = dh::resolve_unreal_environment(ue58, win64, win64, std::span(&capability, 1));
            const auto &requirements = std::get<ResolvedEnvironment>(result.requirements);
            Assert::AreEqual(size_t{3}, requirements.size());
            Assert::IsTrue(requirements.contains(editor) && requirements.contains(automation_tool) &&
                           requirements.contains(dotnet));
        }

        for (const auto capability : {Capability::EditorBuild, Capability::Compilation})
        {
            const auto build = dh::resolve_unreal_environment(ue58, win64, win64, std::span(&capability, 1));
            const auto &build_requirements = std::get<ResolvedEnvironment>(build.requirements);
            Assert::AreEqual(size_t{5}, build_requirements.size());
            Assert::IsTrue(build_requirements.contains(compiler) && build_requirements.contains(sdk) &&
                           build_requirements.contains(editor) &&
                           build_requirements.contains(automation_tool) &&
                           build_requirements.contains(dotnet));
        }

        const auto empty = dh::resolve_unreal_environment(ue58, win64, win64, {});
        Assert::IsTrue(std::get<ResolvedEnvironment>(empty.requirements).empty());

        constexpr Capability mixed[]{Capability::AssetValidation, Capability::EditorBuild,
                                     Capability::Packaging, Capability::Packaging};
        const auto combined = dh::resolve_unreal_environment(ue58, win64, win64, mixed);
        Assert::IsTrue(std::get<ResolvedEnvironment>(combined.requirements).at(compiler).sources.size() == 1);
    }

    TEST_METHOD(RejectsUnqualifiedIdentityAndHostOrTarget)
    {
        constexpr UnrealBuildIdentity mismatches[]{
            {launcher, {5, 8, 5}, 58902052, "55116800"},
            {launcher, {5, 8, 4}, 58902053, "55116800"},
            {launcher, {5, 8, 4}, 58902052, "different"},
            {dh::UnrealDistribution::Source, {5, 8, 4}, 58902052, "55116800"},
            {dh::UnrealDistribution::Unknown, {5, 8, 4}, 58902052, "55116800"},
            {launcher, {5, 9, 0}, 60738873, "60738873"},
            {launcher, {5, 9, 0}, 60738873, "60738873", 2},
            {launcher, {5, 9, 0}, 61469031, "60738873"},
            {dh::UnrealDistribution::Source, {5, 9, 0}, 0, ""},
        };
        for (const auto &build : mismatches)
        {
            Assert::ExpectException<std::invalid_argument>(
                [&] { dh::resolve_unreal_environment(build, win64, win64, {}); });
        }

        for (const auto platform :
             {UnrealEnvironmentPlatform::Linux, UnrealEnvironmentPlatform::MacOS,
              UnrealEnvironmentPlatform::WindowsArm64, UnrealEnvironmentPlatform::Unknown})
        {
            Assert::ExpectException<std::invalid_argument>(
                [&] { dh::resolve_unreal_environment(ue58, platform, win64, {}); });
            Assert::ExpectException<std::invalid_argument>(
                [&] { dh::resolve_unreal_environment(ue58, win64, platform, {}); });
        }
    }

    TEST_METHOD(SourceRecipeChecksServicedCompilerAndSdkRanges)
    {
        constexpr UnrealBuildIdentity source{
            UnrealDistribution::Source, {5, 9, 0}, 0, "", {}, "3eff67728f3af055923319b71972e86b39cc77bd"};
        constexpr Capability compile[]{Capability::Compilation};
        const auto resolution = dh::resolve_unreal_environment(source, win64, win64, compile);
        Assert::AreEqual(1u, resolution.recipe_version);
        Assert::IsTrue(resolution.distribution == UnrealDistribution::Source);
        const auto &requirements = std::get<ResolvedEnvironment>(resolution.requirements);
        const auto &compiler_version = requirements.at(compiler).versions;
        Assert::IsFalse(compiler_version.accepts({14, 50, 35722}));
        Assert::IsTrue(compiler_version.accepts({14, 50, 35723}));
        Assert::IsTrue(compiler_version.accepts({14, 50, 35739}));
        Assert::IsFalse(compiler_version.accepts({14, 51, 0}));
        const auto &sdk_version = requirements.at(sdk).versions;
        Assert::IsFalse(sdk_version.accepts({10, 0, 22000}));
        Assert::IsTrue(sdk_version.accepts({10, 0, 22621}));
        Assert::IsTrue(sdk_version.accepts({10, 0, 26100}));
        Assert::IsFalse(requirements.contains(editor));
        Assert::IsFalse(requirements.contains(automation_tool));
        Assert::IsFalse(requirements.contains(pak));

        constexpr Capability build_editor[]{Capability::EditorBuild};
        const auto editor_resolution = dh::resolve_unreal_environment(source, win64, win64, build_editor);
        const auto &editor_requirements = std::get<ResolvedEnvironment>(editor_resolution.requirements);
        Assert::IsTrue(editor_requirements.contains(automation_tool));
        Assert::IsFalse(editor_requirements.contains(editor));

        auto different = source;
        different.changelist = 1;
        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::resolve_unreal_environment(different, win64, win64, {}); });
    }

    TEST_METHOD(ComposesParsedCustomEnvironmentsAndReportsConflictsWithProvenance)
    {
        const auto definition = dh::parse(R"(format 1
engine unreal { project = "Game.uproject" }
environment studio {
    extends = "engine.default"
    tool python { version = "3.13.2" }
}
environment compatible {
    extends = "studio"
    sdk windows_sdk { version = "10.0.26100" }
}
environment incompatible {
    extends = "studio"
    sdk windows_sdk { version = "10.0.22621" }
}
environment isolated {
    sdk windows_sdk { version = "10.0.22621" }
}
pipeline qa {
    environment = "compatible"
    package
}
)");
        const auto custom = dh::environment_recipes(definition);
        constexpr Capability package[]{Capability::Packaging};
        const auto compatible = dh::resolve_unreal_environment(
            ue58, win64, win64, package, custom, definition.pipelines.at("qa").selected_environment());
        const auto &requirements = std::get<ResolvedEnvironment>(compatible.requirements);
        const RequirementId python{RequirementKind::tool, "python"};
        Assert::IsTrue(requirements.contains(compiler) && requirements.contains(python));
        Assert::AreEqual(size_t{2}, requirements.at(sdk).sources.size());

        const auto incompatible =
            dh::resolve_unreal_environment(ue58, win64, win64, package, custom, "incompatible");
        const auto &conflict = std::get<dh::environment::VersionConflict>(incompatible.requirements);
        Assert::IsTrue(conflict.id == sdk);
        Assert::IsTrue(conflict.first.recipe == RecipeId{"engine.default"});
        Assert::IsTrue(conflict.second.recipe == RecipeId{"incompatible"});

        constexpr Capability validate[]{Capability::AssetValidation};
        const auto validation =
            dh::resolve_unreal_environment(ue58, win64, win64, validate, custom, "incompatible");
        Assert::IsTrue(std::get<ResolvedEnvironment>(validation.requirements).contains(editor));

        const auto isolated = dh::resolve_unreal_environment(ue58, win64, win64, package, custom, "isolated");
        Assert::AreEqual(size_t{1}, std::get<ResolvedEnvironment>(isolated.requirements).size());
    }
};
} // namespace tests
