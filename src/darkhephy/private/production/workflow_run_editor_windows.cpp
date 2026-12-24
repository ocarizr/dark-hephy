#include "production/workflow_run.hpp"
#include <algorithm>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/paths.hpp>
#include <unreal/editor_bundle.hpp>

namespace dh::production
{
void wire_ugs_engine(ugs::EditorPorts &editor, ugs::ApplicationPorts &update)
{
    editor.eligible = unreal_detail::ugs_editor_payload_path;
    editor.identity = unreal_detail::ugs_editor_identity;
    editor.build = unreal_detail::build_ugs_editor;
    update.build = [](const fs::path &root, const fs::path &work, const fs::path &output,
                      const std::string &version) {
        return unreal_detail::publish_ugs_application_tools(root, work, output, version,
                                                            {{}, platform::cancellation_requested});
    };
}

Result<int> WorkflowRun::publish_editor_archive(const ArchiveBinding &effect, size_t index)
{
    const auto producer = editor_archives.find(effect.producer_step);
    if (producer == editor_archives.end())
    {
        return Result<int>::failure(
            {ErrorCode::InvalidState, "Publish did not receive a verified UGS archive"});
    }

    const auto &[archive, version] = producer->second;
    auto published =
        record_perforce_publication(o.providers, effect, archive, version,
                                    out / (step_directory_prefix + std::to_string(index)), o.report);
    if (auto *error = published.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    return Result<int>::success(0);
}

Result<int> WorkflowRun::perform_editor(execution::Step &current)
{
    const auto &step = current.resolved();
    const auto index = current.index();
    const auto product = out / (step_directory_prefix + std::to_string(index));
    const auto &bundle = *step.editor_bundle;
    if (resume_receipt)
    {
        const auto &build = plan.steps()[bundle.build_step - 1].build;
        auto root = require_engine_root(o);
        if (auto *error = root.error_if())
        {
            return Result<int>::failure(std::move(*error));
        }

        auto project = unreal_project(o, plan.engine());
        if (auto *error = project.error_if())
        {
            return Result<int>::failure(std::move(*error));
        }

        auto receipt = platform::path_from_utf8(*resume_receipt);
        if (auto *error = receipt.error_if())
        {
            return Result<int>::failure(std::move(*error));
        }

        auto reused =
            ugs::resume_editor(*root.value_if(), *project.value_if(), *build, bundle, product,
                               *receipt.value_if(), *resume_pin, check_stop, o.providers.editor_distribution);
        if (auto *error = reused.error_if())
        {
            return Result<int>::failure(std::move(*error));
        }

        auto reported = o.report.path(
            {application::RunPathKind::OperationOutput, reused.value_if()->zip.path, step.operation});
        if (auto *error = reported.error_if())
        {
            return Result<int>::failure(std::move(*error));
        }

        editor_archives.emplace(index, std::move(*reused.value_if()));
        return Result<int>::success(0);
    }

    const auto verified = editor_builds.find(bundle.build_step);
    if (verified == editor_builds.end())
    {
        return Result<int>::failure(
            {ErrorCode::InvalidState, "Editor bundle did not receive a verified build"});
    }

    const bool prepare_publication = std::ranges::any_of(plan.steps(), [&](const auto &consumer) {
        return consumer.archive_publish && consumer.archive_publish->producer_step == index;
    });
    auto root = require_engine_root(o);
    if (auto *error = root.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    auto project = unreal_project(o, plan.engine());
    if (auto *error = project.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    auto exported =
        ugs::export_editor(*root.value_if(), *project.value_if(), bundle, product, verified->second,
                           prepare_publication, check_stop, o.providers.editor_distribution.inspect);
    if (auto *error = exported.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    auto &[archive, version] = *exported.value_if();
    if (version)
    {
        editor_archives.emplace(index, ugs::Archive{archive, std::move(*version)});
    }

    auto reported = o.report.path({application::RunPathKind::OperationOutput, archive.path, step.operation});
    if (auto *error = reported.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    return Result<int>::success(0);
}

Result<std::optional<int>> WorkflowRun::perform_editor_build(execution::Step &current)
{
    const auto &step = current.resolved();
    const auto index = current.index();
    const auto product = out / (step_directory_prefix + std::to_string(index));
    const auto *bundle = ugs_build(plan.steps(), index);
    if (!bundle)
    {
        return Result<std::optional<int>>::success();
    }

    if (resume_receipt)
    {
        auto reported = o.report.verify_retained_bundle(step.operation);
        if (auto *error = reported.error_if())
        {
            return Result<std::optional<int>>::failure(std::move(*error));
        }

        return Result<std::optional<int>>::success(0);
    }

    auto reported = o.report.path({application::RunPathKind::OperationOutput, product, step.operation});
    if (auto *error = reported.error_if())
    {
        return Result<std::optional<int>>::failure(std::move(*error));
    }

    auto root = require_engine_root(o);
    if (auto *error = root.error_if())
    {
        return Result<std::optional<int>>::failure(std::move(*error));
    }

    auto project = unreal_project(o, plan.engine());
    if (auto *error = project.error_if())
    {
        return Result<std::optional<int>>::failure(std::move(*error));
    }

    auto built = o.providers.editor_distribution.build(*root.value_if(), *project.value_if(), *step.build,
                                                       *bundle, product, process, check_stop,
                                                       o.providers.editor_distribution.inspect);
    if (auto *error = built.error_if())
    {
        return Result<std::optional<int>>::failure(std::move(*error));
    }

    editor_builds.emplace(index, std::move(*built.value_if()));
    return Result<std::optional<int>>::success(0);
}

Result<void> WorkflowRun::prepare_editor_resume()
{
    auto receipt = public_environment(ugs_resume_receipt);
    if (auto *error = receipt.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto pin = public_environment(ugs_resume_sha256);
    if (auto *error = pin.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    resume_receipt = std::move(*receipt.value_if());
    resume_pin = std::move(*pin.value_if());
    if (resume_receipt.has_value() != resume_pin.has_value())
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Set both the UGS resume receipt and its independent SHA-256 pin"});
    }

    return Result<void>::success();
}
} // namespace dh::production
