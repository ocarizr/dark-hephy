#include <algorithm>
#include <cassert>
#include <charconv>
#include <environment/requirements_and_recipes.hpp>
#include <set>
#include <stdexcept>
#include <utility>

namespace dh::environment
{
std::optional<Version> parse_version(std::string_view text)
{
    Version version{};
    std::uint32_t *const components[]{&version.major, &version.minor, &version.patch, &version.revision};
    for (auto *component : components)
    {
        if (text.empty())
        {
            return std::nullopt;
        }

        const auto separator = text.find('.');
        const auto digits = text.substr(0, separator);
        const auto end = digits.data() + digits.size();
        const auto [next, error] = std::from_chars(digits.data(), end, *component);
        if (error != std::errc{} || next != end)
        {
            return std::nullopt;
        }

        if (separator == std::string_view::npos)
        {
            return version;
        }

        text.remove_prefix(separator + 1);
    }

    return std::nullopt;
}

std::string version_text(Version version)
{
    auto text = std::to_string(version.major) + "." + std::to_string(version.minor) + "." +
                std::to_string(version.patch);
    if (version.revision != 0)
    {
        text += "." + std::to_string(version.revision);
    }

    return text;
}

std::string version_text(const VersionConstraint &constraint)
{
    const auto lower = constraint.minimum();
    const auto upper = constraint.maximum();
    if (lower && lower == upper)
    {
        return version_text(*lower);
    }

    if (lower && upper)
    {
        return version_text(*lower) + " through " + version_text(*upper);
    }

    if (lower)
    {
        return "at least " + version_text(*lower);
    }

    if (upper)
    {
        return "at most " + version_text(*upper);
    }

    return "any version";
}

Result<std::string_view> kind_name(RequirementKind kind)
{
    switch (kind)
    {
    case RequirementKind::tool:
        return Result<std::string_view>::success("tool");
    case RequirementKind::sdk:
        return Result<std::string_view>::success("sdk");
    case RequirementKind::runtime:
        return Result<std::string_view>::success("runtime");
    }

    return Result<std::string_view>::failure(
        {ErrorCode::InvalidState, "Unknown environment requirement kind"});
}

Inspection inspect(const VersionConstraint &required, Observation observed)
{
    auto state = InspectionState::undetectable;
    switch (observed.state)
    {
    case ObservationState::missing:
        state = InspectionState::missing;
        break;
    case ObservationState::undetectable:
        break;
    case ObservationState::present:
        if (observed.version)
        {
            state = required.accepts(*observed.version) ? InspectionState::satisfied
                                                        : InspectionState::incompatible;
        }
        else if (!required.minimum() && !required.maximum())
        {
            state = InspectionState::satisfied;
        }

        break;
    }

    return {state, required, std::move(observed)};
}

Result<std::string_view> state_name(InspectionState state)
{
    switch (state)
    {
    case InspectionState::satisfied:
        return Result<std::string_view>::success("satisfied");
    case InspectionState::missing:
        return Result<std::string_view>::success("missing");
    case InspectionState::incompatible:
        return Result<std::string_view>::success("incompatible");
    case InspectionState::undetectable:
        return Result<std::string_view>::success("undetectable");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidState, "Unknown inspection state"});
}

VersionConstraint::VersionConstraint(std::optional<Version> minimum, std::optional<Version> maximum)
    : minimum_(minimum), maximum_(maximum)
{
}

VersionConstraint VersionConstraint::at_least(Version version)
{
    return {version, {}};
}

VersionConstraint VersionConstraint::at_most(Version version)
{
    return {{}, version};
}

VersionConstraint VersionConstraint::exact(Version version)
{
    return {version, version};
}

std::optional<Version> VersionConstraint::minimum() const
{
    return minimum_;
}

std::optional<Version> VersionConstraint::maximum() const
{
    return maximum_;
}

bool VersionConstraint::accepts(Version version) const
{
    return (!minimum_ || version >= *minimum_) && (!maximum_ || version <= *maximum_);
}

std::optional<VersionConstraint> VersionConstraint::intersect(const VersionConstraint &other) const
{
    const auto &minimum = std::max(minimum_, other.minimum_);
    auto maximum = maximum_;
    if (other.maximum_ && (!maximum || *other.maximum_ < *maximum))
    {
        maximum = other.maximum_;
    }

    if (minimum && maximum && *minimum > *maximum)
    {
        return std::nullopt;
    }

    return VersionConstraint{minimum, maximum};
}

namespace
{
using RecipeIndex = std::map<RecipeId, const Recipe *>;
using Declarations = std::map<RequirementId, std::set<ConstraintSource>>;

class RecipeTraversal
{
  public:
    explicit RecipeTraversal(const RecipeIndex &index) : index_(index)
    {
    }

    std::optional<Resolution> visit(const RecipeId &id)
    {
        if (available_.contains(id))
        {
            return std::nullopt;
        }

        path_.push_back(id);
        if (!active_.insert(id).second)
        {
            return RecipeConflict{RecipeIssue::cycle, path_};
        }

        const auto found = index_.find(id);
        if (found == index_.end())
        {
            return RecipeConflict{RecipeIssue::missing, path_};
        }

        const auto &recipe = *found->second;
        std::set<RecipeId> dependencies(recipe.includes.begin(), recipe.includes.end());
        if (recipe.parent)
        {
            dependencies.insert(*recipe.parent);
        }

        std::set<RequirementId> inherited;
        for (const auto &dependency : dependencies)
        {
            if (auto conflict = visit(dependency))
            {
                return conflict;
            }

            const auto &requirements = available_.at(dependency);
            inherited.insert(requirements.begin(), requirements.end());
        }

        std::optional<RequirementId> unknown;
        for (const auto &override_requirement : recipe.overrides)
        {
            const auto &target = override_requirement.id;
            if (!inherited.contains(target) && (!unknown || target < *unknown))
            {
                unknown = target;
            }
        }

        if (unknown)
        {
            return UnknownOverride{id, *unknown};
        }

        for (const auto &requirement : recipe.requirements)
        {
            inherited.insert(requirement.id);
            declarations_[requirement.id].insert({id, DeclarationKind::requirement, requirement.versions});
        }

        for (const auto &override_requirement : recipe.overrides)
        {
            declarations_[override_requirement.id].insert(
                {id, DeclarationKind::refinement, override_requirement.versions});
        }

        available_.emplace(id, std::move(inherited));
        active_.erase(id);
        path_.pop_back();
        return std::nullopt;
    }

    Resolution combine() const
    {
        ResolvedEnvironment environment;
        for (const auto &[id, declarations] : declarations_)
        {
            ResolvedRequirement requirement;
            for (const auto &source : declarations)
            {
                auto intersection = requirement.versions.intersect(source.versions);
                if (!intersection)
                {
                    // If inclusive intervals have no common version, at least two are disjoint.
                    const auto witness = std::find_if(
                        requirement.sources.begin(), requirement.sources.end(),
                        [&](const auto &previous) { return !previous.versions.intersect(source.versions); });
                    assert(witness != requirement.sources.end());
                    return VersionConflict{id, *witness, source};
                }

                requirement.versions = *intersection;
                requirement.sources.push_back(source);
            }

            environment.emplace(id, std::move(requirement));
        }

        return environment;
    }

  private:
    const RecipeIndex &index_;
    std::map<RecipeId, std::set<RequirementId>> available_;
    std::set<RecipeId> active_;
    std::vector<RecipeId> path_;
    Declarations declarations_;
};
} // namespace

Resolution resolve(std::span<const Recipe> catalog, std::span<const RecipeId> selected)
{
    RecipeIndex index;
    std::optional<RecipeId> duplicate;
    for (const auto &recipe : catalog)
    {
        if (!index.emplace(recipe.id, &recipe).second && (!duplicate || recipe.id < *duplicate))
        {
            duplicate = recipe.id;
        }
    }

    if (duplicate)
    {
        return RecipeConflict{RecipeIssue::duplicate, {*duplicate}};
    }

    RecipeTraversal traversal{index};
    const std::set<RecipeId> roots(selected.begin(), selected.end());
    for (const auto &root : roots)
    {
        if (auto conflict = traversal.visit(root))
        {
            return std::move(*conflict);
        }
    }

    return traversal.combine();
}

Result<ResolvedEnvironment> require_resolved(Resolution resolution)
{
    if (auto *resolved = std::get_if<ResolvedEnvironment>(&resolution))
    {
        return Result<ResolvedEnvironment>::success(std::move(*resolved));
    }

    if (const auto *conflict = std::get_if<VersionConflict>(&resolution))
    {
        auto kind = kind_name(conflict->id.kind);
        if (auto *error = kind.error_if())
        {
            return Result<ResolvedEnvironment>::failure(std::move(*error));
        }

        return Result<ResolvedEnvironment>::failure(
            {ErrorCode::InvalidInput,
             "Conflicting versions for " + std::string(*kind.value_if()) + " '" + conflict->id.name +
                 "' in environments '" + conflict->first.recipe.name + "' (" +
                 version_text(conflict->first.versions) + ") and '" + conflict->second.recipe.name + "' (" +
                 version_text(conflict->second.versions) + ")"});
    }

    if (const auto *recipe = std::get_if<RecipeConflict>(&resolution))
    {
        std::string path;
        for (const auto &entry : recipe->path)
        {
            if (!path.empty())
            {
                path += " -> ";
            }

            path += entry.name;
        }

        const auto issue = recipe->issue == RecipeIssue::cycle     ? "Environment inheritance cycle: "
                           : recipe->issue == RecipeIssue::missing ? "Unknown environment in: "
                                                                   : "Duplicate environment: ";
        return Result<ResolvedEnvironment>::failure({ErrorCode::InvalidInput, issue + path});
    }

    return Result<ResolvedEnvironment>::failure(
        {ErrorCode::InvalidState, "Unexpected refinement in a workflow environment"});
}

bool uses_engine_environment(std::span<const Recipe> catalog, std::string_view selected)
{
    for (size_t depth = 0; depth < catalog.size() && selected != engine_default_recipe; ++depth)
    {
        const auto found =
            std::ranges::find_if(catalog, [&](const auto &recipe) { return recipe.id.name == selected; });
        if (found == catalog.end() || !found->parent)
        {
            return false;
        }

        selected = found->parent->name;
    }

    return selected == engine_default_recipe;
}

} // namespace dh::environment
