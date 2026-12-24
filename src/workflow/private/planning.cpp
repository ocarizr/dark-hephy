#include "planning_context.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

namespace dh
{
using namespace workflow_detail;

namespace
{
Result<std::string> qualify_target(const QualifyBuildTarget &qualify, const build::BuildSpecification &spec,
                                   const ResolvedPackageOptions &package,
                                   std::optional<SourceLocation> source)
{
    if (!qualify)
    {
        return Result<std::string>::failure({ErrorCode::Unavailable, std::bad_function_call{}.what()});
    }

    auto qualified = qualify(spec, package);
    if (auto *error = qualified.error_if(); error && source && error->code == ErrorCode::InvalidInput)
    {
        error->message = at_source(*source, error->message);
    }

    return qualified;
}

Result<void> qualify_step_build(const Step &step, ResolvedStep &resolved, const QualifyBuildTarget &qualify)
{
    if (!resolved.build || !has_explicit_build_request(step))
    {
        return Result<void>::success();
    }

    if (!qualify)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, at_source(step.source, "Build target qualification is unavailable")});
    }

    auto &build = *resolved.build;
    auto qualify_target_result = qualify_target(qualify, build.specification, resolved.package, step.source);
    if (auto *error = qualify_target_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto target = std::move(*qualify_target_result.value_if());
    auto attached = attach_build_target(build, std::move(target));
    if (auto *error = attached.error_if())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, at_source(step.source, error->message)});
    }

    return Result<void>::success();
}

Result<void> complete_step(const PlanStepContext &context, ResolvedStep &resolved,
                           const PlanningOptions &options)
{
    const auto &step = context.steps[context.index];
    auto qualify_step_build_result = qualify_step_build(step, resolved, options.qualify_build);
    if (auto *error = qualify_step_build_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (step.operation == Operation::Package && context.file.edition == DefinitionEdition::Format2)
    {
        const auto parts =
            step.package.name ? std::span<const ContextInterpolation>(step.package.name->value.interpolations)
                              : std::span<const ContextInterpolation>{};
        auto evidence = options.inspect_package_naming
                            ? options.inspect_package_naming(*resolved.build, parts)
                            : Result<PackageNamingEvidence>::success();
        if (auto *error = evidence.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto resolve_package_name_result =
            resolve_package_name(step, context.file.engine, *resolved.build, context.adapter.package_naming,
                                 *evidence.value_if(), resolved.package);
        if (auto *error = resolve_package_name_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }
    else if (step.operation == Operation::EditorBundle)
    {
        auto select_editor_bundle_result = select_editor_bundle(context);
        if (auto *error = select_editor_bundle_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto selection = std::move(*select_editor_bundle_result.value_if());
        auto resolve_result = build::resolve(build::BuildOperation::Build, {}, context.host);
        if (auto *error = resolve_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto game = std::move(*resolve_result.value_if());
        auto qualify_target_result = qualify_target(options.qualify_build, game, {}, {});
        if (auto *error = qualify_target_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto target = std::move(*qualify_target_result.value_if());
        auto attach_bundle_target_result = attach_bundle_target(step, selection, resolved, std::move(target));
        if (auto *error = attach_bundle_target_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (options.inspect_editor_source)
        {
            auto source = options.inspect_editor_source();
            if (auto *error = source.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            resolved.editor_bundle->source = std::move(*source.value_if());
            context.prior[selection.build_step - 1].build->editor_code_changelist =
                resolved.editor_bundle->source->code_change();
        }
    }

    return Result<void>::success();
}

Result<std::string_view> choose_recipe(const Definition &file, std::string_view name, PlanningScope scope)
{
    const auto pipeline = file.pipelines.find(name);
    if (pipeline == file.pipelines.end())
    {
        return Result<std::string_view>::success(environment::engine_default_recipe);
    }

    auto selected = bind_pipeline_environment(file, pipeline->second);
    if (auto *error = selected.error_if())
    {
        return Result<std::string_view>::failure(std::move(*error));
    }

    const auto recipe = *selected.value_if();
    if (scope == PlanningScope::Workflow && file.edition == DefinitionEdition::Format2 &&
        recipe != environment::engine_default_recipe)
    {
        auto checked =
            validate_environment_recipe(file, offline_environment_recipes(file), {std::string(recipe)});
        if (auto *error = checked.error_if())
        {
            return Result<std::string_view>::failure(std::move(*error));
        }
    }

    return selected;
}

Result<void> build_steps(const Definition &file, const std::vector<Step> &steps,
                         std::vector<ResolvedStep> &planned, HostTarget host, const EngineAdapter &adapter,
                         const PlanningOptions &options)
{
    size_t package_step = 0;
    for (size_t index = 0; index < steps.size(); ++index)
    {
        const PlanStepContext context{file,         steps, planned, index,
                                      package_step, host,  adapter, options.policy};
        auto resolved = resolve_step(context);
        if (auto *error = resolved.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto &step = *resolved.value_if();
        auto completed = complete_step(context, step, options);
        if (!completed)
        {
            return completed;
        }

        planned.push_back(std::move(step));
        if (steps[index].operation == Operation::Package)
        {
            package_step = index + 1;
        }
    }

    return Result<void>::success();
}
} // namespace

struct workflow_detail::PlanBuilder
{
    static Result<ResolvedPlan> build(const Definition &, std::string_view, std::span<const EngineAdapter>,
                                      HostTarget, const PlanningOptions &);
};

Result<ResolvedPlan> workflow_detail::PlanBuilder::build(const Definition &file, std::string_view name,
                                                         std::span<const EngineAdapter> adapters,
                                                         HostTarget host, const PlanningOptions &options)
{
    if (file.has_unbound_inputs)
    {
        return Result<ResolvedPlan>::failure(
            {ErrorCode::InvalidInput, "Planning requires bound public inputs"});
    }

    auto resolve_adapter_result =
        resolve_adapter(adapters, file.engine.provider, file.engine.provider_source);
    if (auto *error = resolve_adapter_result.error_if())
    {
        return Result<ResolvedPlan>::failure(std::move(*error));
    }

    const auto adapter = std::move(*resolve_adapter_result.value_if());
    auto workflow_steps_result = workflow_steps(file, name);
    if (auto *error = workflow_steps_result.error_if())
    {
        return Result<ResolvedPlan>::failure(std::move(*error));
    }

    const auto steps = std::move(*workflow_steps_result.value_if());
    ResolvedPlan result(name, file.engine, host);
    auto bindings = options.scope == PlanningScope::Definition
                        ? validate_bindings(file, host, options.policy)
                        : validate_workflow_steps(file, steps, host, options.policy);
    if (auto *error = bindings.error_if())
    {
        return Result<ResolvedPlan>::failure(std::move(*error));
    }

    auto recipe = choose_recipe(file, name, options.scope);
    if (auto *error = recipe.error_if())
    {
        return Result<ResolvedPlan>::failure(std::move(*error));
    }

    result.environment_plan.recipe = *recipe.value_if();
    auto planned = build_steps(file, steps, result.resolved_steps, host, *adapter, options);
    if (auto *error = planned.error_if())
    {
        return Result<ResolvedPlan>::failure(std::move(*error));
    }

    if (options.inspect)
    {
        const auto selected = result.environment_selection();
        auto observed = options.inspect(selected);
        if (auto *error = observed.error_if())
        {
            return Result<ResolvedPlan>::failure(std::move(*error));
        }

        if (auto &evidence = *observed.value_if())
        {
            auto plan_dependencies_result =
                plan_dependencies(result.environment_plan, selected, std::move(*evidence), options);
            if (auto *error = plan_dependencies_result.error_if())
            {
                return Result<ResolvedPlan>::failure(std::move(*error));
            }
        }
    }

    return Result<ResolvedPlan>::success(std::move(result));
}

Result<ResolvedPlan> plan(const Definition &file, std::string_view name,
                          std::span<const EngineAdapter> adapters, HostTarget host,
                          const PlanningOptions &options)
{
    return workflow_detail::PlanBuilder::build(file, name, adapters, host, options);
}

} // namespace dh
