#pragma once

#include <compare>
#include <environment/contracts/observation.hpp>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <result/result.hpp>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace dh::environment
{
// Inclusive bounds on numeric versions. An omitted bound is unconstrained.
class VersionConstraint
{
  public:
    VersionConstraint() = default;
    static VersionConstraint at_least(Version version);
    static VersionConstraint at_most(Version version);
    static auto between(Version minimum, Version maximum);
    static VersionConstraint exact(Version version);
    std::optional<Version> minimum() const;
    std::optional<Version> maximum() const;
    bool accepts(Version version) const;
    std::optional<VersionConstraint> intersect(const VersionConstraint &other) const;
    auto operator<=>(const VersionConstraint &) const = default;

  private:
    VersionConstraint(std::optional<Version> minimum, std::optional<Version> maximum);
    std::optional<Version> minimum_;
    std::optional<Version> maximum_;
};

inline auto VersionConstraint::between(Version minimum, Version maximum)
{
    if (minimum > maximum)
    {
        return Result<VersionConstraint>::failure(
            {ErrorCode::InvalidInput, "Minimum version exceeds maximum version"});
    }

    return Result<VersionConstraint>::success(VersionConstraint{minimum, maximum});
}

std::optional<Version> parse_version(std::string_view text);
std::string version_text(Version version);
std::string version_text(const VersionConstraint &constraint);
Result<std::string_view> kind_name(RequirementKind kind);

enum class InspectionState
{
    satisfied,
    missing,
    incompatible,
    undetectable
};

struct Inspection
{
    InspectionState state;
    VersionConstraint required;
    Observation detected;
};

Inspection inspect(const VersionConstraint &required, Observation observed);
Result<std::string_view> state_name(InspectionState state);

struct Requirement
{
    RequirementId id;
    VersionConstraint versions;
};

struct Recipe
{
    RecipeId id;
    std::optional<RecipeId> parent;
    std::vector<RecipeId> includes;
    std::vector<Requirement> requirements;
    std::vector<Requirement> overrides;
};

enum class DeclarationKind
{
    requirement,
    refinement
};

struct ConstraintSource
{
    RecipeId recipe;
    DeclarationKind declaration;
    VersionConstraint versions;
    auto operator<=>(const ConstraintSource &) const = default;
};

struct ResolvedRequirement
{
    VersionConstraint versions;
    std::vector<ConstraintSource> sources;
    bool operator==(const ResolvedRequirement &) const = default;
};

using ResolvedEnvironment = std::map<RequirementId, ResolvedRequirement>;

struct VersionConflict
{
    RequirementId id;
    ConstraintSource first;
    ConstraintSource second;
};

enum class RecipeIssue
{
    duplicate,
    missing,
    cycle
};

struct RecipeConflict
{
    RecipeIssue issue;
    // From the selected recipe to the missing reference or repeated cycle node.
    std::vector<RecipeId> path;
};

struct UnknownOverride
{
    RecipeId recipe;
    RequirementId id;
};

using Resolution = std::variant<ResolvedEnvironment, VersionConflict, RecipeConflict, UnknownOverride>;

// Resolves selected recipes together by intersecting their constraints. Overrides refine requirements
// supplied by a parent or include, so the inherited bounds still apply.
// Requirements sort by kind and name, sources by recipe, declaration kind and bounds.
Resolution resolve(std::span<const Recipe> catalog, std::span<const RecipeId> selected);

enum class MachineComponent
{
    Msvc,
    WindowsSdk,
    VcRuntime,
    NetFxSdk
};

Result<ResolvedEnvironment> require_resolved(Resolution resolution);
bool uses_engine_environment(std::span<const Recipe> catalog, std::string_view selected);
} // namespace dh::environment

namespace dh
{
enum class DependencyScope
{
    Worker,
    Machine,
    Checkout
};

struct DependencyInspection
{
    environment::RequirementId id;
    environment::Inspection inspection;
    bool from_engine;
    std::optional<environment::MachineComponent> machine_component{};
    DependencyScope scope = DependencyScope::Worker;
};
} // namespace dh

namespace dh::environment
{
struct EngineRequirementObservation
{
    Observation observed;
    DependencyScope scope = DependencyScope::Worker;
    std::optional<MachineComponent> machine_component{};
};

struct EngineRecipe
{
    Resolution requirements;
    std::optional<unsigned> version{};
};

struct Readiness
{
    std::vector<DependencyInspection> requirements;
    std::string unresolved_recipe;
    std::optional<unsigned> recipe_version{};
};

// These observers produce facts without consulting operator policy or modifying the worker.
using ResolveEngineRecipe = std::function<Result<EngineRecipe>(std::span<const Recipe>)>;
using ObserveEngineRequirement = std::function<Result<std::optional<EngineRequirementObservation>>(
    const RequirementId &, const VersionConstraint &)>;

Result<Readiness> inspect_readiness(std::vector<Recipe> catalog, std::string_view selected,
                                    const std::filesystem::path &worker_root, bool preview,
                                    const ResolveEngineRecipe &resolve_engine = {},
                                    const ObserveEngineRequirement &observe_engine = {});
} // namespace dh::environment
