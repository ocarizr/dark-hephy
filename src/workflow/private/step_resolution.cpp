#include "planning_context.hpp"

namespace dh::workflow_detail
{
void attach_build_target(ResolvedBuild &build, std::string target)
{
    if (build.specification.target && build.specification.target != target)
    {
        throw std::invalid_argument("The resolved build target differs from the explicit name");
    }

    build.target = std::move(target);
}

EditorBundleSelection select_editor_bundle(const PlanStepContext &context)
{
    const auto &step = context.steps[context.index];
    auto selection =
        context.policy.select_editor_bundle(context.file, context.steps, context.index, context.host);
    const auto &producer = context.prior.at(selection.build_step - 1).build;
    if (!producer || !producer->target)
    {
        throw std::invalid_argument(at_source(step.source, selection.missing_editor_target));
    }

    artifacts::validate_logical_name(selection.name);
    return selection;
}

void attach_bundle_target(const Step &step, const EditorBundleSelection &selection, ResolvedStep &resolved,
                          std::string target)
{
    if (!build::valid_target_name(target))
    {
        throw std::invalid_argument(at_source(step.source, selection.missing_game_target));
    }

    resolved.editor_bundle = ResolvedEditorBundle{selection.name, selection.build_step, std::move(target)};
}

ResolvedStep resolve_step(const PlanStepContext &context)
{
    const auto &[file, steps, prior, index, package_step, host, adapter, policy] = context;
    const auto &step = steps[index];
    ResolvedStep resolved{step.operation, {}};
    switch (step.operation)
    {
    case Operation::Publish:
        resolve_publication(context, resolved);
        return resolved;
    case Operation::ConsumeSecret:
        resolved.secret = bind_secret(file, step);
        return resolved;
    case Operation::UgsUpdate:
        resolved.ugs_update = step.ugs_update;
        return resolved;
    case Operation::Package:
        resolved.package = bind_package(file, step.package);
        break;
    default:
        break;
    }

    require_step_capabilities(step, adapter, resolved);
    switch (step.operation)
    {
    case Operation::Build:
    case Operation::BuildEditor:
    case Operation::Package:
        resolved.build = ResolvedBuild{bind_build_request(step, host)};
        break;
    default:
        break;
    }

    return resolved;
}
} // namespace dh::workflow_detail