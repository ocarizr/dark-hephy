#pragma once

#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace dh::environment
{
enum class RequirementKind
{
    tool,
    sdk,
    runtime
};

struct RequirementId
{
    RequirementKind kind;
    std::string name;
    auto operator<=>(const RequirementId &) const = default;
};

// Numeric components compare lexicographically; omitted components are zero.
struct Version
{
    std::uint32_t major{};
    std::uint32_t minor{};
    std::uint32_t patch{};
    std::uint32_t revision{};
    auto operator<=>(const Version &) const = default;
};

// Inclusive bounds on numeric versions. An omitted bound is unconstrained.
class VersionConstraint
{
  public:
    VersionConstraint(std::optional<Version> minimum = {}, std::optional<Version> maximum = {});
    static VersionConstraint exact(Version version);
    std::optional<Version> minimum() const;
    std::optional<Version> maximum() const;
    bool accepts(Version version) const;
    std::optional<VersionConstraint> intersect(const VersionConstraint &other) const;
    auto operator<=>(const VersionConstraint &) const = default;

  private:
    std::optional<Version> minimum_;
    std::optional<Version> maximum_;
};

std::optional<Version> parse_version(std::string_view text);
std::string version_text(Version version);
std::string version_text(const VersionConstraint &constraint);
std::string_view kind_name(RequirementKind kind);

enum class ObservationState
{
    present,
    missing,
    undetectable
};

enum class InspectionState
{
    satisfied,
    missing,
    incompatible,
    undetectable
};

struct Observation
{
    ObservationState state;
    std::optional<Version> version;
    std::string detail;
};

struct Inspection
{
    InspectionState state;
    VersionConstraint required;
    Observation detected;
};

Inspection inspect(const VersionConstraint &required, Observation observed);
std::string_view state_name(InspectionState state);

struct RecipeId
{
    std::string name;
    auto operator<=>(const RecipeId &) const = default;
};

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
} // namespace dh::environment
