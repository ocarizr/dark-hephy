#include "planning_context.hpp"
#include <algorithm>
#include <set>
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

Result<std::string_view> status_name(EnvironmentPlanStatus status)
{
    switch (status)
    {
    case EnvironmentPlanStatus::Uninspected:
        return Result<std::string_view>::success("uninspected");
    case EnvironmentPlanStatus::Ready:
        return Result<std::string_view>::success("ready");
    case EnvironmentPlanStatus::Preparable:
        return Result<std::string_view>::success("preparable");
    case EnvironmentPlanStatus::Blocked:
        return Result<std::string_view>::success("blocked");
    case EnvironmentPlanStatus::Unknown:
        return Result<std::string_view>::success("unknown");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidState, "Unknown environment plan status"});
}

Result<std::string_view> disposition_name(DependencyDisposition disposition)
{
    switch (disposition)
    {
    case DependencyDisposition::Reused:
        return Result<std::string_view>::success("reused");
    case DependencyDisposition::Preparable:
        return Result<std::string_view>::success("preparable");
    case DependencyDisposition::Blocked:
        return Result<std::string_view>::success("blocked");
    case DependencyDisposition::Denied:
        return Result<std::string_view>::success("denied");
    case DependencyDisposition::Unknown:
        return Result<std::string_view>::success("unknown");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidState, "Unknown dependency disposition"});
}

namespace workflow_detail
{
Result<std::string_view> bind_pipeline_environment(const Definition &file, const Pipeline &pipeline)
{
    if (pipeline.environment && unbound(pipeline.environment->source))
    {
        return Result<std::string_view>::success(environment::engine_default_recipe);
    }

    const auto selected = pipeline.selected_environment();
    if (selected != environment::engine_default_recipe && !file.environments.contains(selected))
    {
        const auto source = pipeline.environment->source;
        if (file.edition == DefinitionEdition::Format2)
        {
            return Result<std::string_view>::failure(
                fail_reference(file, environment_kind, selected, source, file.environments));
        }

        return Result<std::string_view>::failure(
            {ErrorCode::InvalidInput,
             at_source(source, "unknown environment '" + std::string(selected) + "'")});
    }

    return Result<std::string_view>::success(selected);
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

namespace
{
Result<void> report_recipe_conflict(const Definition &file, const environment::RecipeConflict &reference)
{
    // Duplicate names are rejected by the parser and cannot enter the definition map.
    const auto &path = reference.path;
    if (path.size() < 2)
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Missing environment inheritance path"});
    }

    const auto declaration = file.environments.find(path[path.size() - 2].name);
    if (declaration == file.environments.end() || !declaration->second.parent)
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Missing parent environment declaration"});
    }

    const auto &parent = *declaration->second.parent;
    if (reference.issue == environment::RecipeIssue::missing)
    {
        if (file.edition == DefinitionEdition::Format2)
        {
            return Result<void>::failure(
                fail_reference(file, environment_kind, parent.value.name, parent.source, file.environments));
        }

        return Result<void>::failure(
            {ErrorCode::InvalidInput,
             at_source(parent.source, "unknown parent environment '" + parent.value.name + "'")});
    }

    const auto start =
        file.edition == DefinitionEdition::Format2 ? std::ranges::find(path, path.back()) : path.begin();
    std::string message = "environment inheritance cycle: " + start->name;
    for (auto node = start + 1; node != path.end(); ++node)
    {
        message += " -> " + node->name;
    }

    return Result<void>::failure({ErrorCode::InvalidInput, at_source(parent.source, message)});
}

Result<void> report_version_conflict(const Definition &file, const environment::RecipeId &id,
                                     const environment::VersionConflict &conflict)
{
    const auto *inherited = &conflict.first.recipe.name;
    const auto *local = &conflict.second.recipe.name;
    if (file.edition == DefinitionEdition::Format2)
    {
        // Resolver witnesses are ordered by recipe ID. The first witness on the selected
        // recipe's parent chain is the local declaration.
        auto descendant = id.name;
        while (descendant != *inherited && descendant != *local)
        {
            const auto declaration = file.environments.find(descendant);
            if (declaration == file.environments.end() || !declaration->second.parent)
            {
                return Result<void>::failure(
                    {ErrorCode::InvalidState, "Missing environment conflict witness"});
            }

            descendant = declaration->second.parent->value.name;
        }

        if (descendant == *inherited)
        {
            std::swap(inherited, local);
        }
    }

    const auto recipe = file.environments.find(*local);
    if (recipe == file.environments.end())
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Missing environment conflict recipe"});
    }

    const auto requirement = recipe->second.requirements.find(conflict.id);
    if (requirement == recipe->second.requirements.end())
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Missing environment conflict requirement"});
    }

    auto kind = environment::kind_name(conflict.id.kind);
    if (auto *error = kind.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto message = std::string("conflicting versions for ") + std::string(*kind.value_if()) + " '" +
                         conflict.id.name + "' in environments '" + *inherited + "' and '" + *local + "'";
    return Result<void>::failure(
        {ErrorCode::InvalidInput, at_source(requirement->second.version.source, message)});
}
} // namespace

Result<void> validate_environment_recipe(const Definition &file, std::span<const environment::Recipe> catalog,
                                         const environment::RecipeId &id)
{
    const auto result = environment::resolve(catalog, std::span(&id, 1));
    if (const auto *reference = std::get_if<environment::RecipeConflict>(&result))
    {
        return report_recipe_conflict(file, *reference);
    }

    if (const auto *conflict = std::get_if<environment::VersionConflict>(&result))
    {
        return report_version_conflict(file, id, *conflict);
    }

    if (!std::holds_alternative<environment::ResolvedEnvironment>(result))
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Unexpected environment recipe resolution"});
    }

    return Result<void>::success();
}

namespace
{
template <typename Action>
Result<void> apply_preparation(PlannedDependency &entry, std::vector<Action> &actions,
                               std::variant<Action, provisioning::Unavailable> preparation,
                               std::string_view reason)
{
    if (auto *action = std::get_if<Action>(&preparation))
    {
        actions.push_back(std::move(*action));
        entry.disposition = DependencyDisposition::Preparable;
        entry.reason = reason;
        return Result<void>::success();
    }

    auto *unavailable = std::get_if<provisioning::Unavailable>(&preparation);
    if (!unavailable)
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Missing preparation outcome"});
    }

    entry.disposition = unavailable->failure == provisioning::Failure::Denied
                            ? DependencyDisposition::Denied
                            : DependencyDisposition::Blocked;
    entry.reason = std::move(unavailable->reason);

    return Result<void>::success();
}

Result<void> evaluate_missing(PlannedDependency &entry, EnvironmentPlan &result, bool setup, bool unresolved,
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
        auto preview = options.find_machine_installation(*entry.dependency.machine_component,
                                                         entry.dependency.inspection.required);
        if (auto *error = preview.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto apply_preparation_2_result =
            apply_preparation(entry, result.machine_installs, std::move(*preview.value_if()),
                              "The operator grant and verified payload cover this requirement");
        if (auto *error = apply_preparation_2_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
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
        auto preview = options.find_preparation(entry.dependency);
        if (auto *error = preview.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto apply_preparation_result =
            apply_preparation(entry, result.actions, std::move(*preview.value_if()),
                              "The operator authorized preparation of this exact dependency");
        if (auto *error = apply_preparation_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }
    else
    {
        entry.reason = "No supported preparation is available";
    }

    return Result<void>::success();
}

Result<PlannedDependency> evaluate_dependency(DependencyInspection dependency, EnvironmentPlan &result,
                                              bool setup, bool unresolved, const PlanningOptions &options)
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
    case environment::InspectionState::missing: {
        auto evaluate_missing_result = evaluate_missing(entry, result, setup, unresolved, options);
        if (auto *error = evaluate_missing_result.error_if())
        {
            return Result<PlannedDependency>::failure(std::move(*error));
        }

        break;
    }
    }

    return Result<PlannedDependency>::success(std::move(entry));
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

Result<void> plan_dependencies(EnvironmentPlan &result, const WorkflowEnvironment &selected,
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
        auto evaluate_dependency_result =
            evaluate_dependency(std::move(dependency), result, selected.setup, unresolved, options);
        if (auto *error = evaluate_dependency_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        result.requirements.push_back(std::move(*evaluate_dependency_result.value_if()));
    }

    result.status = readiness(result, unresolved, checkout_blocked);

    return Result<void>::success();
}
} // namespace workflow_detail

} // namespace dh
