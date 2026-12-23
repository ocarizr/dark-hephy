#include "planning_context.hpp"
#include <stdexcept>

namespace dh::workflow_detail
{
Result<EditorBundleSelection> read_selection(const PlanningPolicy &policy, const Definition &file,
                                             PlanningPolicy::Steps steps, size_t index, HostTarget host)
{
    try
    {
        return Result<EditorBundleSelection>::success(policy.select_editor_bundle(file, steps, index, host));
    }
    catch (const std::invalid_argument &error)
    {
        return Result<EditorBundleSelection>::failure({ErrorCode::InvalidInput, error.what()});
    }
}

Result<ArchiveBinding> bind_selected_archive(const PlanningPolicy &policy, const Definition &file,
                                             PlanningPolicy::Steps steps, size_t index, HostTarget host,
                                             const std::string &store)
{
    try
    {
        return Result<ArchiveBinding>::success(policy.bind_archive(file, steps, index, host, store));
    }
    catch (const std::invalid_argument &error)
    {
        return Result<ArchiveBinding>::failure({ErrorCode::InvalidInput, error.what()});
    }
}

Result<void> validate_selected_archive(const PlanningPolicy &policy, const Definition &file,
                                       PlanningPolicy::Steps steps, size_t index, HostTarget host)
{
    try
    {
        policy.validate_independent_archive(file, steps, index, host);
    }
    catch (const std::invalid_argument &error)
    {
        return Result<void>::failure({ErrorCode::InvalidInput, error.what()});
    }

    return Result<void>::success();
}

Result<void> attach_build_target(ResolvedBuild &build, std::string target)
{
    if (build.specification.target && build.specification.target != target)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "The resolved build target differs from the explicit name"});
    }

    build.target = std::move(target);

    return Result<void>::success();
}

Result<EditorBundleSelection> select_editor_bundle(const PlanStepContext &context)
{
    const auto &step = context.steps[context.index];
    auto read_selection_result =
        read_selection(context.policy, context.file, context.steps, context.index, context.host);
    if (auto *error = read_selection_result.error_if())
    {
        return Result<EditorBundleSelection>::failure(std::move(*error));
    }

    auto selection = std::move(*read_selection_result.value_if());
    if (selection.build_step == 0 || selection.build_step > context.prior.size())
    {
        return Result<EditorBundleSelection>::failure(
            {ErrorCode::InvalidState, "Missing planned Editor bundle producer"});
    }

    const auto &producer = context.prior[selection.build_step - 1].build;
    if (!producer || !producer->target)
    {
        return Result<EditorBundleSelection>::failure(
            {ErrorCode::InvalidInput, at_source(step.source, selection.missing_editor_target)});
    }

    auto check_logical_name_result = check_logical_name(selection.name);
    if (auto *error = check_logical_name_result.error_if())
    {
        return Result<EditorBundleSelection>::failure(std::move(*error));
    }

    return Result<EditorBundleSelection>::success(selection);
}

Result<void> attach_bundle_target(const Step &step, const EditorBundleSelection &selection,
                                  ResolvedStep &resolved, std::string target)
{
    if (!build::valid_target_name(target))
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, at_source(step.source, selection.missing_game_target)});
    }

    resolved.editor_bundle = ResolvedEditorBundle{selection.name, selection.build_step, std::move(target)};

    return Result<void>::success();
}

Result<ResolvedStep> resolve_step(const PlanStepContext &context)
{
    const auto &[file, steps, prior, index, package_step, host, adapter, policy] = context;
    const auto &step = steps[index];
    ResolvedStep resolved{step.operation, {}};
    switch (step.operation)
    {
    case Operation::Publish: {
        auto resolve_publication_result = resolve_publication(context, resolved);
        if (auto *error = resolve_publication_result.error_if())
        {
            return Result<ResolvedStep>::failure(std::move(*error));
        }

        return Result<ResolvedStep>::success(resolved);
    }
    case Operation::ConsumeSecret: {
        auto bind_secret_result = bind_secret(file, step);
        if (auto *error = bind_secret_result.error_if())
        {
            return Result<ResolvedStep>::failure(std::move(*error));
        }

        resolved.secret = std::move(*bind_secret_result.value_if());
        return Result<ResolvedStep>::success(resolved);
    }
    case Operation::UgsUpdate:
        resolved.ugs_update = step.ugs_update;
        return Result<ResolvedStep>::success(resolved);
    case Operation::Package: {
        auto bind_package_result = bind_package(file, step.package);
        if (auto *error = bind_package_result.error_if())
        {
            return Result<ResolvedStep>::failure(std::move(*error));
        }

        resolved.package = std::move(*bind_package_result.value_if());
        break;
    }
    default:
        break;
    }

    auto require_step_capabilities_result = require_step_capabilities(step, adapter, resolved);
    if (auto *error = require_step_capabilities_result.error_if())
    {
        return Result<ResolvedStep>::failure(std::move(*error));
    }

    switch (step.operation)
    {
    case Operation::Build:
    case Operation::BuildEditor:
    case Operation::Package: {
        auto bind_build_request_result = bind_build_request(step, host);
        if (auto *error = bind_build_request_result.error_if())
        {
            return Result<ResolvedStep>::failure(std::move(*error));
        }

        resolved.build = ResolvedBuild{std::move(*bind_build_request_result.value_if())};
        break;
    }
    default:
        break;
    }

    return Result<ResolvedStep>::success(resolved);
}
} // namespace dh::workflow_detail