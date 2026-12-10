#include "../src/language.hpp"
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
            {{launcher, {5, 9, 0}, 60738873, "60738873", 2}, {14, 50, 35717}, {}},
        };
        constexpr Capability capabilities[]{Capability::DevelopmentPackage, Capability::PackageSceneSelection,
                                            Capability::PackageBootScene, Capability::StrictPackage};
        const auto sdk_pin = VersionConstraint::exact({10, 0, 26100, 0});
        for (const auto &test : cases)
        {
            const auto result = dh::resolve_unreal_environment(test.build, win64, win64, capabilities);
            Assert::AreEqual(1u, result.recipe_version);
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
        const auto selected = dh::workflow_environment(definition, "inspect");
        Assert::IsTrue(selected.recipe == "inherited");
        Assert::IsTrue(selected.capabilities ==
                       std::vector{Capability::AssetValidation, Capability::AutomationTests});
        const auto result = dh::resolve_unreal_environment(
            ue58, win64, win64, selected.capabilities, dh::environment_recipes(definition), selected.recipe);
        const auto &requirements = std::get<ResolvedEnvironment>(result.requirements);
        Assert::AreEqual(size_t{3}, requirements.size());
        Assert::IsTrue(requirements.contains(editor));
        Assert::IsTrue(requirements.contains({RequirementKind::sdk, "studio_sdk"}));
        Assert::IsTrue(requirements.contains({RequirementKind::tool, "compiler"}));
    }

    TEST_METHOD(BundledDotnetProbeReadsInstalledSdkVersionWithoutRunningIt)
    {
        namespace fs = std::filesystem;
        using dh::environment::InspectionState;
        const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();

        struct Fixture
        {
            fs::path root;

            ~Fixture()
            {
                std::error_code error;
                fs::remove_all(root, error);
            }
        } fixture{fs::temp_directory_path() / ("darkhephy-dotnet-probe-" + std::to_string(ticks))};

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
            Assert::AreEqual(size_t{1}, requirements.size());
            Assert::IsTrue(requirements.contains(editor));
        }

        constexpr Capability build_editor[]{Capability::EditorBuild};
        const auto build = dh::resolve_unreal_environment(ue58, win64, win64, build_editor);
        const auto &build_requirements = std::get<ResolvedEnvironment>(build.requirements);
        Assert::AreEqual(size_t{4}, build_requirements.size());
        Assert::IsTrue(build_requirements.contains(compiler) && build_requirements.contains(sdk) &&
                       build_requirements.contains(automation_tool) && build_requirements.contains(dotnet));

        const auto empty = dh::resolve_unreal_environment(ue58, win64, win64, {});
        Assert::IsTrue(std::get<ResolvedEnvironment>(empty.requirements).empty());

        constexpr Capability mixed[]{Capability::AssetValidation, Capability::EditorBuild,
                                     Capability::DevelopmentPackage, Capability::DevelopmentPackage};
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
            {launcher, {5, 9, 0}, 60738873, "60738873", 1},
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
        constexpr Capability package[]{Capability::DevelopmentPackage};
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
