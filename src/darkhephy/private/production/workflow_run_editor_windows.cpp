#include "darkhephy/unreal/unreal_ugs.hpp"
#include "workflow_run.hpp"
#include <algorithm>
#include <fstream>

namespace dh::production
{
int WorkflowRun::publish_editor_archive(const ArchiveBinding &effect, size_t index)
{
    const auto &[archive, version] = editor_archives.at(effect.producer_step);
    record_perforce_publication(o.providers, effect, archive, version,
                                out / (step_directory_prefix + std::to_string(index)), o.report);
    return 0;
}

int WorkflowRun::perform_editor(execution::Step &current)
{
    const auto &step = current.resolved();
    const auto index = current.index();
    const auto product = out / (step_directory_prefix + std::to_string(index));
    const auto &bundle = step.editor_bundle;
    if (resume_receipt)
    {
        const auto &build = plan.steps()[bundle->build_step - 1].build;
        auto reused = unreal_detail::resume_ugs_editor(
            require_engine_root(o), unreal_project(o, plan.engine()), *build, *bundle, product,
            from_utf8(*resume_receipt), *resume_pin, stop_if_cancelled, o.providers.editor_source);
        o.report.path({application::RunPathKind::OperationOutput, reused.first.path, step.operation});
        editor_archives.emplace(index, std::move(reused));
        return 0;
    }

    if (!bundle->source ||
        unreal_detail::inspect_ugs_source(unreal_project(o, plan.engine()), require_engine_root(o),
                                          o.providers.editor_source) != dh::editor_source(*bundle))
    {
        throw std::runtime_error("UGS source changed after the editor build");
    }

    const auto &verified = editor_builds.at(bundle->build_step);
    const auto archive =
        artifacts::export_zip(verified, product / artifacts::zip_export_directory, stop_if_cancelled);
    std::ofstream receipt(product / "editor-bundle.json", std::ios::binary);
    receipt.exceptions(std::ios::badbit | std::ios::failbit);
    receipt << artifacts::editor_bundle_receipt(verified, archive);
    receipt.close();
    if (std::ranges::any_of(plan.steps(), [&](const auto &consumer) {
            return consumer.archive_publish && consumer.archive_publish->producer_step == index;
        }))
    {
        editor_archives.emplace(index, std::pair(archive, artifacts::editor_archive_version(
                                                              {verified, archive}, stop_if_cancelled)));
    }

    o.report.path({application::RunPathKind::OperationOutput, archive.path, step.operation});
    return 0;
}

std::optional<int> WorkflowRun::perform_editor_build(execution::Step &current)
{
    const auto &step = current.resolved();
    const auto index = current.index();
    const auto product = out / (step_directory_prefix + std::to_string(index));
    if (const auto *bundle = ugs_build(plan.steps(), index))
    {
        if (resume_receipt)
        {
            o.report.verify_retained_bundle(step.operation);
            return 0;
        }

        o.report.path({application::RunPathKind::OperationOutput, product, step.operation});
        editor_builds.emplace(
            index, unreal_detail::build_ugs_editor(require_engine_root(o), unreal_project(o, plan.engine()),
                                                   *step.build, *bundle, product, process, stop_if_cancelled,
                                                   o.providers.editor_source));
        return 0;
    }

    return std::nullopt;
}

void WorkflowRun::prepare_editor_resume()
{
    resume_receipt = public_environment(ugs_resume_receipt);
    resume_pin = public_environment(ugs_resume_sha256);
    if (resume_receipt.has_value() != resume_pin.has_value())
    {
        throw std::invalid_argument("Set both the UGS resume receipt and its independent SHA-256 pin");
    }
}
} // namespace dh::production
