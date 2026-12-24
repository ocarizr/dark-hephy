#include "production/publication_run.hpp"
#include "production/workflow_run.hpp"
#include <unreal/package_evidence.hpp>

namespace dh::production
{
Result<void> WorkflowRun::prepare_engine_step(const ResolvedStep &step)
{
    if (!environment.recipe_version)
    {
        return Result<void>::success();
    }

    auto source = inspect_source();
    if (auto *error = source.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto activated = activate_environment(environment, *source.value_if(), process);
    if (auto *error = activated.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto refreshed = refresh_engine();
    if (auto *error = refreshed.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return qualify_step(step);
}

Result<void> WorkflowRun::verify_engine_step_source(const ResolvedStep &step)
{
    auto ready = prepare_engine_step(step);
    if (auto *error = ready.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!installed)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidState, "Engine operation requires an installed engine"});
    }

    return verify_package_source(installed->project, step.package, o.providers.project_source);
}

Result<void> WorkflowRun::retain_product(const ResolvedStep &step, size_t index, const fs::path &product,
                                         std::optional<artifacts::VerifiedProduct> verified)
{
    const auto requested = publication_products.find(index);
    if (step.package.archive && !verified)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidState, "Package archive requires verified product evidence"});
    }

    if (step.package.archive)
    {
        auto exported =
            artifacts::export_zip(*verified, product / artifacts::zip_export_directory, check_stop);
        if (auto *error = exported.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto &archive = *exported.value_if();
        auto export_report =
            o.report.archive({index, archive.path, archive.archive.bytes, archive.archive.sha256,
                              archive.content.sha256, archive.content_policy});
        if (auto *error = export_report.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (requested != publication_products.end())
        {
            publication_exports.emplace(index, std::move(archive));
        }
    }

    if (requested != publication_products.end())
    {
        requested->second = std::move(verified);
    }

    return Result<void>::success();
}

Result<int> WorkflowRun::perform_engine(execution::Step &current)
{
    const auto &step = current.resolved();
    const auto index = current.index();
    const auto product = out / (step_directory_prefix + std::to_string(index));
    auto editor = perform_editor_build(current);
    if (auto *error = editor.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    if (const auto &status = *editor.value_if())
    {
        return Result<int>::success(*status);
    }

    auto ready = verify_engine_step_source(step);
    if (auto *error = ready.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    const auto requested = publication_products.find(index);
    std::optional<artifacts::VerifiedProduct> verified;
    auto *capture = requested != publication_products.end() || step.package.archive ? &verified : nullptr;
    auto reported = o.report.path({application::RunPathKind::OperationOutput, product, step.operation});
    if (auto *error = reported.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    auto tools = installed->tools;
    tools.git_workspace = o.git_workspace;
    const auto ports = o.providers.unreal(std::move(tools));
    const bool selected =
        !step.package.scenes.empty() || step.package.boot || step.package.strict.value_or(false);
    const auto observed = ports.probe({installed->tools.root, plan.host(), selected});
    auto ran = current.run_engine(
        observed, installed->project, product, ports, ports,
        [&](const auto &request, const auto &work) { return ports.run(request, work, capture, process); });
    if (auto *error = ran.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    auto active = check_stop();
    if (auto *error = active.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    const auto &result = ran.value_if()->get();
    auto failed = engine_result_failed(result, step.operation, o.report);
    if (auto *error = failed.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    if (*failed.value_if())
    {
        return Result<int>::success(1);
    }

    auto collected = verify_collected_product(result, capture);
    if (auto *error = collected.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    auto retained = retain_product(step, index, product, std::move(verified));
    if (auto *error = retained.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    return Result<int>::success(0);
}
} // namespace dh::production
