#include "workflow_detail.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

namespace dh
{
using namespace workflow_detail;

namespace
{
void qualify_step_build(const Step &step, ResolvedStep &resolved, const QualifyBuildTarget &qualify)
{
    if (!resolved.build || !has_explicit_build_request(step))
    {
        return;
    }

    if (!qualify)
    {
        throw std::invalid_argument(at_source(step.source, "Build target qualification is unavailable"));
    }

    try
    {
        auto &build = *resolved.build;
        attach_build_target(build, qualify(build.specification, resolved.package));
    }
    catch (const std::invalid_argument &error)
    {
        throw std::invalid_argument(at_source(step.source, error.what()));
    }
}

void complete_step(const PlanStepContext &context, ResolvedStep &resolved, const PlanningOptions &options)
{
    const auto &step = context.steps[context.index];
    qualify_step_build(step, resolved, options.qualify_build);
    if (step.operation == Operation::Package && context.file.edition == DefinitionEdition::Format2)
    {
        const auto parts =
            step.package.name ? std::span<const ContextInterpolation>(step.package.name->value.interpolations)
                              : std::span<const ContextInterpolation>{};
        const auto evidence = options.inspect_package_naming
                                  ? options.inspect_package_naming(*resolved.build, parts)
                                  : PackageNamingEvidence{};
        resolve_package_name(step, context.file.engine, *resolved.build, context.adapter.package_naming,
                             evidence, resolved.package);
    }
    else if (step.operation == Operation::EditorBundle)
    {
        const auto selection = select_editor_bundle(context);
        const auto game = build::resolve(build::BuildOperation::Build, {}, context.host);
        attach_bundle_target(step, selection, resolved, options.qualify_build(game, {}));
        if (options.inspect_editor_source)
        {
            resolved.editor_bundle->source = options.inspect_editor_source();
            context.prior.at(selection.build_step - 1).build->editor_code_changelist =
                resolved.editor_bundle->source->code_change;
        }
    }
}
} // namespace

ResolvedPlan plan(const Definition &file, std::string_view name, std::span<const EngineAdapter> adapters,
                  HostTarget host, const PlanningOptions &options)
{
    if (file.has_unbound_inputs)
    {
        throw std::invalid_argument("Planning requires bound public inputs");
    }

    const auto &adapter = resolve_adapter(adapters, file.engine.provider, file.engine.provider_source);
    const auto steps = workflow_steps(file, name);
    ResolvedPlan result(name, file.engine, host);
    result.environment_plan.recipe = environment::engine_default_recipe;
    if (options.scope == PlanningScope::Definition)
    {
        validate_bindings(file, host, options.policy);
    }
    else
    {
        validate_workflow_steps(file, steps, host, options.policy);
    }

    if (const auto pipeline = file.pipelines.find(name); pipeline != file.pipelines.end())
    {
        const auto recipe = bind_pipeline_environment(file, pipeline->second);
        if (options.scope == PlanningScope::Workflow && file.edition == DefinitionEdition::Format2 &&
            recipe != environment::engine_default_recipe)
        {
            validate_environment_recipe(file, offline_environment_recipes(file), {std::string(recipe)});
        }

        result.environment_plan.recipe = recipe;
    }

    size_t package_step = 0;
    for (size_t index = 0; index < steps.size(); ++index)
    {
        const auto &step = steps[index];
        const PlanStepContext context{file, steps,   result.resolved_steps, index, package_step,
                                      host, adapter, options.policy};
        auto resolved = resolve_step(context);
        complete_step(context, resolved, options);
        result.resolved_steps.push_back(std::move(resolved));
        if (step.operation == Operation::Package)
        {
            package_step = index + 1;
        }
    }

    if (options.inspect)
    {
        const auto selected = result.environment_selection();
        if (auto evidence = options.inspect(selected))
        {
            plan_dependencies(result.environment_plan, selected, std::move(*evidence), options);
        }
    }

    return result;
}

int execute_plan(const ResolvedPlan &plan, const std::function<int(const ResolvedStep &, size_t)> &perform,
                 const VerifyEnvironment &verify)
{
    for (const auto &step : plan.steps())
    {
        if (step.package.content_policy)
        {
            require_content_policy_scenes(*step.package.content_policy, !step.package.scenes.empty());
        }
    }

    const bool qualified =
        std::ranges::any_of(plan.steps(), [](const auto &step) { return step.build && step.build->target; });
    const auto &environment = plan.environment();
    const bool setup = !plan.steps().empty() && plan.steps().front().operation == Operation::Setup;
    if (!environment.machine_installs.empty())
    {
        throw std::invalid_argument("Complete managed machine setup in a separate worker invocation");
    }

    if (setup || qualified || environment.recipe_version ||
        environment.recipe != environment::engine_default_recipe)
    {
        if (!verify || (environment.status != EnvironmentPlanStatus::Ready &&
                        environment.status != EnvironmentPlanStatus::Preparable))
        {
            throw std::invalid_argument("The workflow environment is not ready for execution");
        }

        verify(environment);
    }

    size_t index = 0;
    for (const auto &step : plan.steps())
    {
        ++index;
        if (step.operation == Operation::Setup)
        {
            continue;
        }

        if (const auto status = perform(step, index); status != 0)
        {
            return status;
        }
    }

    return 0;
}
} // namespace dh
