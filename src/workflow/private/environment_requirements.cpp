#include "planning_context.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

namespace dh
{
std::vector<environment::Recipe> environment_recipes(const Definition &file)
{
    std::vector<environment::Recipe> catalog;
    catalog.reserve(file.environments.size());
    for (const auto &[name, declaration] : file.environments)
    {
        environment::Recipe recipe{{name}, {}, {}, {}, {}};
        if (bound(declaration.parent))
        {
            recipe.parent = declaration.parent->value;
        }

        for (const auto &[id, requirement] : declaration.requirements)
        {
            if (unbound(requirement.version.source))
            {
                continue;
            }

            recipe.requirements.push_back(
                {id, environment::VersionConstraint::exact(requirement.version.value)});
        }

        catalog.push_back(std::move(recipe));
    }

    return catalog;
}

WorkflowEnvironment ResolvedPlan::environment_selection() const
{
    WorkflowEnvironment result{environment_plan.recipe,
                               {},
                               !steps().empty() && steps().front().operation == Operation::Setup,
                               host(),
                               steps()};
    for (const auto &step : steps())
    {
        for (const auto capability : step.required_capabilities)
        {
            if (std::ranges::find(result.capabilities, capability) == result.capabilities.end())
            {
                result.capabilities.push_back(capability);
            }
        }
    }

    return result;
}

std::string_view status_name(EnvironmentPlanStatus status)
{
    switch (status)
    {
    case EnvironmentPlanStatus::Uninspected:
        return "uninspected";
    case EnvironmentPlanStatus::Ready:
        return "ready";
    case EnvironmentPlanStatus::Preparable:
        return "preparable";
    case EnvironmentPlanStatus::Blocked:
        return "blocked";
    case EnvironmentPlanStatus::Unknown:
        return "unknown";
    }

    throw std::logic_error("Unknown environment plan status");
}

std::string_view disposition_name(DependencyDisposition disposition)
{
    switch (disposition)
    {
    case DependencyDisposition::Reused:
        return "reused";
    case DependencyDisposition::Preparable:
        return "preparable";
    case DependencyDisposition::Blocked:
        return "blocked";
    case DependencyDisposition::Denied:
        return "denied";
    case DependencyDisposition::Unknown:
        return "unknown";
    }

    throw std::logic_error("Unknown dependency disposition");
}

namespace workflow_detail
{
std::string_view bind_pipeline_environment(const Definition &file, const Pipeline &pipeline)
{
    if (pipeline.environment && unbound(pipeline.environment->source))
    {
        return environment::engine_default_recipe;
    }

    const auto selected = pipeline.selected_environment();
    if (selected != environment::engine_default_recipe && !file.environments.contains(selected))
    {
        const auto source = pipeline.environment->source;
        if (file.edition == DefinitionEdition::Format2)
        {
            fail_reference(file, environment_kind, selected, source, file.environments);
        }

        throw std::invalid_argument(at_source(source, "unknown environment '" + std::string(selected) + "'"));
    }

    return selected;
}

std::vector<environment::Recipe> offline_environment_recipes(const Definition &file)
{
    auto catalog = environment_recipes(file);
    for (auto &recipe : catalog)
    {
        // Offline binding leaves the engine-supplied parent for the adapter to resolve.
        if (recipe.parent && recipe.parent->name == environment::engine_default_recipe)
        {
            recipe.parent.reset();
        }
    }

    return catalog;
}

void validate_environment_recipe(const Definition &file, std::span<const environment::Recipe> catalog,
                                 const environment::RecipeId &id)
{
    const auto result = environment::resolve(catalog, std::span(&id, 1));
    if (const auto *reference = std::get_if<environment::RecipeConflict>(&result))
    {
        // Duplicate names are rejected by the parser and cannot enter the definition map.
        const auto &path = reference->path;
        const auto &parent = *file.environments.at(path.at(path.size() - 2).name).parent;
        if (reference->issue == environment::RecipeIssue::missing)
        {
            if (file.edition == DefinitionEdition::Format2)
            {
                fail_reference(file, environment_kind, parent.value.name, parent.source, file.environments);
            }

            throw std::invalid_argument(
                at_source(parent.source, "unknown parent environment '" + parent.value.name + "'"));
        }

        const auto start =
            file.edition == DefinitionEdition::Format2 ? std::ranges::find(path, path.back()) : path.begin();
        std::string message = "environment inheritance cycle: " + start->name;
        for (auto node = start + 1; node != path.end(); ++node)
        {
            message += " -> " + node->name;
        }

        throw std::invalid_argument(at_source(parent.source, message));
    }

    if (const auto *conflict = std::get_if<environment::VersionConflict>(&result))
    {
        const auto *inherited = &conflict->first.recipe.name;
        const auto *local = &conflict->second.recipe.name;
        if (file.edition == DefinitionEdition::Format2)
        {
            // Resolver witnesses are ordered by recipe ID. The first witness on the selected
            // recipe's parent chain is the local declaration.
            auto descendant = id.name;
            while (descendant != *inherited && descendant != *local)
            {
                descendant = file.environments.at(descendant).parent->value.name;
            }

            if (descendant == *inherited)
            {
                std::swap(inherited, local);
            }
        }

        const auto &requirement = file.environments.at(*local).requirements.at(conflict->id);
        const auto message = std::string("conflicting versions for ") +
                             std::string(environment::kind_name(conflict->id.kind)) + " '" +
                             conflict->id.name + "' in environments '" + *inherited + "' and '" + *local +
                             "'";
        throw std::invalid_argument(at_source(requirement.version.source, message));
    }
}

namespace
{
template <typename Action>
void apply_preparation(PlannedDependency &entry, std::vector<Action> &actions,
                       std::variant<Action, provisioning::Unavailable> preparation, std::string_view reason)
{
    if (auto *action = std::get_if<Action>(&preparation))
    {
        actions.push_back(std::move(*action));
        entry.disposition = DependencyDisposition::Preparable;
        entry.reason = reason;
        return;
    }

    auto &unavailable = std::get<provisioning::Unavailable>(preparation);
    entry.disposition = unavailable.failure == provisioning::Failure::Denied ? DependencyDisposition::Denied
                                                                             : DependencyDisposition::Blocked;
    entry.reason = std::move(unavailable.reason);
}

void evaluate_missing(PlannedDependency &entry, EnvironmentPlan &result, bool setup, bool unresolved,
                      const PlanningOptions &options)
{
    if (!setup)
    {
        entry.reason = "The workflow has no setup step";
    }
    else if (unresolved)
    {
        entry.reason = "Resolve the selected recipe before planning preparation";
    }
    else if (entry.dependency.machine_component && options.find_machine_installation)
    {
        apply_preparation(entry, result.machine_installs,
                          options.find_machine_installation(*entry.dependency.machine_component,
                                                            entry.dependency.inspection.required),
                          "The operator grant and verified payload cover this requirement");
    }
    else if (entry.dependency.scope == DependencyScope::Checkout)
    {
        if (std::ranges::any_of(result.engine_setup, [&](const EngineSetupAction &action) {
                return action.name == entry.dependency.id.name ||
                       std::ranges::find(action.provides, entry.dependency.id.name) != action.provides.end();
            }))
        {
            entry.disposition = DependencyDisposition::Preparable;
            entry.reason = "The source checkout setup action covers this prerequisite";
        }
        else
        {
            entry.reason = "Restore the checkout prerequisite using the reported corrective action";
        }
    }
    else if (options.find_preparation)
    {
        apply_preparation(entry, result.actions, options.find_preparation(entry.dependency),
                          "The operator authorized preparation of this exact dependency");
    }
    else
    {
        entry.reason = "No supported preparation is available";
    }
}

PlannedDependency evaluate_dependency(DependencyInspection dependency, EnvironmentPlan &result, bool setup,
                                      bool unresolved, const PlanningOptions &options)
{
    PlannedDependency entry{std::move(dependency), DependencyDisposition::Blocked, {}};
    switch (entry.dependency.inspection.state)
    {
    case environment::InspectionState::satisfied:
        entry.disposition = DependencyDisposition::Reused;
        break;
    case environment::InspectionState::undetectable:
        entry.disposition = DependencyDisposition::Unknown;
        if (entry.dependency.scope != DependencyScope::Worker)
        {
            entry.reason = "Establish the prerequisite state and rerun doctor before attempting setup";
        }

        break;
    case environment::InspectionState::incompatible:
        entry.reason = "The installed version needs manual correction";
        break;
    case environment::InspectionState::missing:
        evaluate_missing(entry, result, setup, unresolved, options);
        break;
    }

    return entry;
}

EnvironmentPlanStatus readiness(const EnvironmentPlan &plan, bool unresolved, bool checkout_blocked)
{
    if (checkout_blocked || std::ranges::any_of(plan.requirements, [](const auto &entry) {
            return entry.disposition == DependencyDisposition::Blocked ||
                   entry.disposition == DependencyDisposition::Denied;
        }))
    {
        return EnvironmentPlanStatus::Blocked;
    }

    if (unresolved || std::ranges::any_of(plan.requirements, [](const auto &entry) {
            return entry.disposition == DependencyDisposition::Unknown;
        }))
    {
        return EnvironmentPlanStatus::Unknown;
    }

    return plan.actions.empty() && plan.engine_setup.empty() && plan.machine_installs.empty()
               ? EnvironmentPlanStatus::Ready
               : EnvironmentPlanStatus::Preparable;
}
} // namespace

void plan_dependencies(EnvironmentPlan &result, const WorkflowEnvironment &selected,
                       EnvironmentInspection evidence, const PlanningOptions &options)
{
    const bool unresolved = !evidence.unresolved_recipe.empty();
    const bool checkout_blocked = !evidence.checkout_blocker.empty();
    result.reason = unresolved ? std::move(evidence.unresolved_recipe) : std::move(evidence.checkout_blocker);
    result.recipe_version = evidence.recipe_version;
    if (selected.setup)
    {
        result.engine_setup = std::move(evidence.engine_setup);
    }

    std::ranges::sort(evidence.requirements, {}, &DependencyInspection::id);
    for (auto &dependency : evidence.requirements)
    {
        result.requirements.push_back(
            evaluate_dependency(std::move(dependency), result, selected.setup, unresolved, options));
    }

    result.status = readiness(result, unresolved, checkout_blocked);
}
} // namespace workflow_detail

} // namespace dh
