#include <CppUnitTest.h>
#include <language/definition_binding.hpp>
#include <test_support/result_test/assertions.hpp>
#include <unreal/adapter.hpp>
#include <unreal/environment.hpp>
#include <workflow/planning.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
namespace
{
using dh::Capability;
using dh::environment::RecipeId;
using dh::environment::RequirementId;
using dh::environment::RequirementKind;
using dh::environment::ResolvedEnvironment;

constexpr auto win64 = dh::UnrealEnvironmentPlatform::Win64;
constexpr dh::UnrealBuildIdentity ue58{dh::UnrealDistribution::EpicLauncher, {5, 8, 4}, 58902052, "55116800"};
const RequirementId compiler{RequirementKind::tool, "msvc"};
const RequirementId sdk{RequirementKind::sdk, "windows_sdk"};
const RequirementId editor{RequirementKind::tool, "unreal_editor"};
const RequirementId automation_tool{RequirementKind::tool, "unreal_automation_tool"};
const RequirementId dotnet{RequirementKind::tool, "unreal_dotnet"};
} // namespace

TEST_CLASS(UnrealWorkflowEnvironmentTests)
{
  public:
    TEST_METHOD(WorkflowInspectionComposesOnlySelectedCapabilitiesAndInheritedRequirements)
    {
        const auto definition = dh::testing::expect_value(dh::parse(
            "format 1\nengine unreal { project = \"Game.uproject\" }\n"
            "environment studio { extends = \"engine.default\" sdk studio_sdk { version = \"2\" } }\n"
            "environment inherited { extends = \"studio\" tool compiler { version = \"3\" } }\n"
            "pipeline inspect { environment = \"inherited\" setup validate test validate }\n"
            "pipeline elsewhere { package }\n"));
        const auto plan = dh::testing::expect_value(
            dh::plan(definition, "inspect", std::span(&dh::unreal_adapter, 1), dh::HostTarget::Windows));
        const auto selected = plan.environment_selection();
        Assert::IsTrue(selected.recipe == "inherited");
        Assert::IsTrue(selected.capabilities ==
                       std::vector{Capability::AssetValidation, Capability::AutomationTests});
        const auto result = dh::testing::expect_value(dh::resolve_unreal_environment(
            ue58, win64, win64, selected.capabilities, dh::environment_recipes(definition), selected.recipe));
        const auto &requirements = std::get<ResolvedEnvironment>(result.requirements);
        Assert::AreEqual(size_t{5}, requirements.size());
        Assert::IsTrue(requirements.contains(editor) && requirements.contains(automation_tool) &&
                       requirements.contains(dotnet));
        Assert::IsTrue(requirements.contains({RequirementKind::sdk, "studio_sdk"}));
        Assert::IsTrue(requirements.contains({RequirementKind::tool, "compiler"}));
    }

    TEST_METHOD(ComposesParsedCustomEnvironmentsAndReportsConflictsWithProvenance)
    {
        const auto definition = dh::testing::expect_value(dh::parse(R"(format 1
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
)"));
        const auto custom = dh::environment_recipes(definition);
        constexpr Capability package[]{Capability::Packaging};
        const auto compatible = dh::testing::expect_value(dh::resolve_unreal_environment(
            ue58, win64, win64, package, custom, definition.pipelines.at("qa").selected_environment()));
        const auto &requirements = std::get<ResolvedEnvironment>(compatible.requirements);
        const RequirementId python{RequirementKind::tool, "python"};
        Assert::IsTrue(requirements.contains(compiler) && requirements.contains(python));
        Assert::AreEqual(size_t{2}, requirements.at(sdk).sources.size());

        const auto incompatible = dh::testing::expect_value(
            dh::resolve_unreal_environment(ue58, win64, win64, package, custom, "incompatible"));
        const auto &conflict = std::get<dh::environment::VersionConflict>(incompatible.requirements);
        Assert::IsTrue(conflict.id == sdk);
        Assert::IsTrue(conflict.first.recipe == RecipeId{"engine.default"});
        Assert::IsTrue(conflict.second.recipe == RecipeId{"incompatible"});

        constexpr Capability validate[]{Capability::AssetValidation};
        const auto validation = dh::testing::expect_value(
            dh::resolve_unreal_environment(ue58, win64, win64, validate, custom, "incompatible"));
        Assert::IsTrue(std::get<ResolvedEnvironment>(validation.requirements).contains(editor));

        const auto isolated = dh::testing::expect_value(
            dh::resolve_unreal_environment(ue58, win64, win64, package, custom, "isolated"));
        Assert::AreEqual(size_t{1}, std::get<ResolvedEnvironment>(isolated.requirements).size());
    }
};
} // namespace tests
