#include "environment.hpp"
#include <algorithm>
#include <cassert>
#include <set>
#include <stdexcept>
#include <utility>

namespace dh::environment
{
VersionConstraint::VersionConstraint(std::optional<Version> minimum, std::optional<Version> maximum)
    : minimum_(minimum), maximum_(maximum)
{
    if (minimum_ && maximum_ && *minimum_ > *maximum_)
    {
        throw std::invalid_argument("Minimum version exceeds maximum version");
    }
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
} // namespace dh::environment
