#include <CppUnitTest.h>
#include <algorithm>
#include <environment/requirements_and_recipes.hpp>

namespace env = dh::environment;
using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
namespace
{
const env::RequirementId compiler{env::RequirementKind::tool, "compiler"};
const env::RequirementId toolkit{env::RequirementKind::sdk, "toolkit"};
const env::RecipeId base{"base"};
const env::RecipeId desktop{"desktop"};
const env::RecipeId tools{"tools"};
constexpr env::Version v1{1}, v2{2}, v3{3}, v4{4};

env::VersionConstraint bounds(env::Version lower, env::Version upper)
{
    auto result = env::VersionConstraint::between(lower, upper);
    Assert::IsTrue(result.has_value());
    return *result.value_if();
}
} // namespace

TEST_CLASS(EnvironmentTests)
{
  public:
    TEST_METHOD(InspectionUsesEvidenceAndNeverAssumesAConstrainedVersion)
    {
        using env::InspectionState;
        using env::ObservationState;
        const auto required = env::VersionConstraint::exact(v2);
        const auto inspect = [&](ObservationState state, std::optional<env::Version> version) {
            return env::inspect(required, {state, version, "diagnostic"});
        };
        const auto match = inspect(ObservationState::present, v2);
        Assert::IsTrue(match.state == InspectionState::satisfied && match.required == required);
        Assert::IsTrue(match.detected.version == v2 && match.detected.detail == "diagnostic");
        Assert::IsTrue(inspect(ObservationState::present, v1).state == InspectionState::incompatible);
        Assert::IsTrue(inspect(ObservationState::missing, {}).state == InspectionState::missing);
        Assert::IsTrue(inspect(ObservationState::undetectable, v2).state == InspectionState::undetectable);
        Assert::IsTrue(inspect(ObservationState::present, {}).state == InspectionState::undetectable);
        Assert::IsTrue(env::inspect({}, {ObservationState::present, {}, {}}).state ==
                       InspectionState::satisfied);
    }

    TEST_METHOD(InvalidBoundsAndInvalidInspectionStateReturnTypedFailures)
    {
        const auto invalid = env::VersionConstraint::between(v4, v1);
        Assert::IsTrue(invalid.error_if() && invalid.error_if()->code == dh::ErrorCode::InvalidInput);
        Assert::IsTrue(invalid.error_if()->message == "Minimum version exceeds maximum version");
        const auto state = env::state_name(static_cast<env::InspectionState>(-1));
        Assert::IsTrue(state.error_if() && state.error_if()->code == dh::ErrorCode::InvalidState);
    }

    TEST_METHOD(PreviewRetainsUnavailableRecipeEvidenceAndStrictModeFails)
    {
        const env::ResolveEngineRecipe resolve = [](std::span<const env::Recipe>) {
            return dh::Result<env::EngineRecipe>::failure(
                {dh::ErrorCode::Unavailable, "Fixture engine unavailable"});
        };
        const auto preview = env::inspect_readiness({}, env::engine_default_recipe, {}, true, resolve);
        Assert::IsTrue(preview.value_if() &&
                       preview.value_if()->unresolved_recipe == "Fixture engine unavailable");
        const auto strict = env::inspect_readiness({}, env::engine_default_recipe, {}, false, resolve);
        Assert::IsTrue(strict.error_if() && strict.error_if()->code == dh::ErrorCode::Unavailable);
    }

    TEST_METHOD(InclusiveConstraintsIntersectAndAcceptNumericVersions)
    {
        const auto minimum = env::VersionConstraint::at_least(v2);
        const auto maximum = env::VersionConstraint::at_most(v3);
        const auto intersection = minimum.intersect(maximum);
        Assert::IsTrue(intersection == bounds(v2, v3));
        Assert::IsTrue(intersection->accepts(v2) && intersection->accepts(v3));
        Assert::IsFalse(intersection->accepts(v1) || intersection->accepts(v4));
        Assert::IsTrue(maximum.intersect(env::VersionConstraint::at_least(v3)) ==
                       env::VersionConstraint::exact(v3));
        Assert::IsFalse(maximum.intersect(env::VersionConstraint::at_least(v4)).has_value());
        Assert::IsTrue(env::VersionConstraint{}.intersect(minimum) == minimum);
        Assert::IsTrue(env::VersionConstraint::exact({2, 10, 1}).accepts({2, 10, 1}));
        Assert::IsFalse(env::VersionConstraint::exact({2, 10, 1}).accepts({2, 1, 10}));
        Assert::IsTrue(env::VersionConstraint::at_most({2, 10, 1, 4}).accepts({2, 10, 1, 3}));
        Assert::IsFalse(env::VersionConstraint::at_most({2, 10, 1, 4}).accepts({2, 10, 1, 5}));
    }

    TEST_METHOD(InheritanceAndCompositionIntersectWithACompatibleOverride)
    {
        const std::vector<env::Recipe> catalog{
            {base, {}, {}, {{compiler, bounds(v1, v3)}}, {}},
            {tools, {}, {}, {{compiler, bounds(v2, v4)}, {toolkit, {}}}, {}},
            {desktop, base, {tools}, {}, {{compiler, env::VersionConstraint::exact(v2)}}},
        };
        const auto result = env::resolve(catalog, std::vector{desktop});
        const auto &resolved = std::get<env::ResolvedEnvironment>(result);
        Assert::AreEqual<size_t>(2, resolved.size());
        const auto &requirement = resolved.at(compiler);
        Assert::IsTrue(requirement.versions == env::VersionConstraint::exact(v2));
        Assert::IsTrue(requirement.sources ==
                       std::vector<env::ConstraintSource>{
                           {base, env::DeclarationKind::requirement, bounds(v1, v3)},
                           {desktop, env::DeclarationKind::refinement, env::VersionConstraint::exact(v2)},
                           {tools, env::DeclarationKind::requirement, bounds(v2, v4)},
                       });
        Assert::IsTrue(resolved.at(toolkit).versions.accepts(v4));
    }

    TEST_METHOD(OverlappingOverridePreservesInheritedBounds)
    {
        const std::vector<env::Recipe> catalog{
            {base, {}, {}, {{compiler, bounds(v1, v3)}}, {}},
            {desktop, base, {}, {}, {{compiler, bounds(v2, v4)}}},
        };
        const auto result = env::resolve(catalog, std::vector{desktop});
        const auto &requirement = std::get<env::ResolvedEnvironment>(result).at(compiler);
        Assert::IsTrue(requirement.versions == bounds(v2, v3));
    }

    TEST_METHOD(SelectedRecipesComposeWithoutAnySetupInput)
    {
        const std::vector<env::Recipe> catalog{
            {base, {}, {}, {{compiler, bounds(v1, v3)}}, {}},
            {tools, {}, {}, {{compiler, bounds(v2, v4)}, {toolkit, {}}}, {}},
        };
        const auto result = env::resolve(catalog, std::vector{tools, base});
        const auto &environment = std::get<env::ResolvedEnvironment>(result);
        Assert::IsTrue(environment.at(compiler).versions == bounds(v2, v3));
        Assert::IsTrue(environment.contains(toolkit));
        Assert::IsTrue(std::get<env::ResolvedEnvironment>(env::resolve(catalog, {})).empty());
    }

    TEST_METHOD(IncompatiblePinsIdentifyTheTwoDeclarations)
    {
        const std::vector<env::Recipe> catalog{
            {desktop, base, {tools}, {}, {{compiler, env::VersionConstraint::exact(v3)}}},
            {tools, {}, {}, {{compiler, env::VersionConstraint::exact(v2)}}, {}},
            {base, {}, {}, {{compiler, bounds(v1, v4)}}, {}},
        };
        const auto result = env::resolve(catalog, std::vector{desktop});
        const auto &conflict = std::get<env::VersionConflict>(result);
        Assert::IsTrue(conflict.id == compiler);
        Assert::IsTrue(conflict.first == env::ConstraintSource{desktop, env::DeclarationKind::refinement,
                                                               env::VersionConstraint::exact(v3)});
        Assert::IsTrue(conflict.second == env::ConstraintSource{tools, env::DeclarationKind::requirement,
                                                                env::VersionConstraint::exact(v2)});
    }

    TEST_METHOD(DiamondAndDuplicateDeclarationsAreDeduplicatedInStableOrder)
    {
        const env::RequirementId sdk_compiler{env::RequirementKind::sdk, compiler.name};
        std::vector<env::Recipe> catalog{
            {tools, base, {}, {{compiler, env::VersionConstraint::at_least(v2)}, {sdk_compiler, {}}}, {}},
            {desktop, base, {tools, base, tools}, {}, {}},
            {base,
             {},
             {},
             {{compiler, bounds(v1, v4)},
              {compiler, bounds(v1, v4)},
              {compiler, env::VersionConstraint::at_most(v3)}},
             {}},
        };
        const auto first = env::resolve(catalog, std::vector{desktop, tools, desktop});
        std::reverse(catalog.begin(), catalog.end());
        std::reverse(catalog.front().requirements.begin(), catalog.front().requirements.end());
        std::reverse(catalog[1].includes.begin(), catalog[1].includes.end());
        const auto second = env::resolve(catalog, std::vector{tools, desktop});
        const auto &resolved = std::get<env::ResolvedEnvironment>(first);
        Assert::IsTrue(resolved == std::get<env::ResolvedEnvironment>(second));
        Assert::AreEqual<size_t>(2, resolved.size());
        Assert::IsTrue(resolved.begin()->first == compiler);
        Assert::AreEqual<size_t>(3, resolved.at(compiler).sources.size());
        Assert::IsTrue(resolved.at(compiler).versions == bounds(v2, v3));
    }

    TEST_METHOD(MissingRecipeReportsTheReferencePath)
    {
        const std::vector<env::Recipe> catalog{{desktop, base, {}, {}, {}}, {base, {}, {tools}, {}, {}}};
        const auto result = env::resolve(catalog, std::vector{desktop});
        const auto &conflict = std::get<env::RecipeConflict>(result);
        Assert::IsTrue(conflict.issue == env::RecipeIssue::missing);
        Assert::IsTrue(conflict.path == std::vector{desktop, base, tools});
        const auto missing = env::resolve(catalog, std::vector{tools});
        Assert::IsTrue(std::get<env::RecipeConflict>(missing).path == std::vector{tools});
    }

    TEST_METHOD(CycleReportsTheClosingEdgeAcrossInheritanceAndIncludes)
    {
        const std::vector<env::Recipe> catalog{{desktop, base, {}, {}, {}}, {base, {}, {desktop}, {}, {}}};
        const auto result = env::resolve(catalog, std::vector{desktop});
        const auto &conflict = std::get<env::RecipeConflict>(result);
        Assert::IsTrue(conflict.issue == env::RecipeIssue::cycle);
        Assert::IsTrue(conflict.path == std::vector{desktop, base, desktop});
    }

    TEST_METHOD(DuplicateRecipeIdsAreRejected)
    {
        const std::vector<env::Recipe> catalog{{base, {}, {}, {}, {}}, {base, {}, {}, {}, {}}};
        const auto result = env::resolve(catalog, std::vector{base});
        const auto &conflict = std::get<env::RecipeConflict>(result);
        Assert::IsTrue(conflict.issue == env::RecipeIssue::duplicate);
        Assert::IsTrue(conflict.path == std::vector{base});
    }

    TEST_METHOD(OverrideMustTargetARequirementInItsOwnDependencies)
    {
        const std::vector<env::Recipe> catalog{
            {base, {}, {}, {{compiler, {}}}, {}},
            {desktop, {}, {}, {}, {{compiler, env::VersionConstraint::exact(v2)}}},
        };
        const auto result = env::resolve(catalog, std::vector{base, desktop});
        const auto &conflict = std::get<env::UnknownOverride>(result);
        Assert::IsTrue(conflict.recipe == desktop);
        Assert::IsTrue(conflict.id == compiler);
    }
};
} // namespace tests
