#include "workflow_run.hpp"
#include <algorithm>
#include <darkhephy/platform_contracts/effects.hpp>
#include <darkhephy/unreal/unreal_ugs.hpp>

namespace dh::production
{
void wire_ugs_engine(ugs::EditorPorts &editor, ugs::ApplicationPorts &update)
{
    editor.eligible = unreal_detail::ugs_editor_payload_path;
    editor.identity = unreal_detail::ugs_editor_identity;
    editor.build = unreal_detail::build_ugs_editor;
    update.build = [](const fs::path &root, const fs::path &work, const fs::path &output,
                      const std::string &version) {
        unreal_detail::publish_ugs_application_tools(root, work, output, version,
                                                     {{}, platform::cancellation_requested});
    };
}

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
        auto reused = ugs::resume_editor(require_engine_root(o), unreal_project(o, plan.engine()), *build,
                                         *bundle, product, from_utf8(*resume_receipt), *resume_pin,
                                         stop_if_cancelled, o.providers.editor_distribution);
        o.report.path({application::RunPathKind::OperationOutput, reused.zip.path, step.operation});
        editor_archives.emplace(index, std::move(reused));
        return 0;
    }

    const auto &verified = editor_builds.at(bundle->build_step);
    const bool prepare_publication = std::ranges::any_of(plan.steps(), [&](const auto &consumer) {
        return consumer.archive_publish && consumer.archive_publish->producer_step == index;
    });
    auto [archive, version] = ugs::export_editor(require_engine_root(o), unreal_project(o, plan.engine()),
                                                 *bundle, product, verified, prepare_publication,
                                                 stop_if_cancelled, o.providers.editor_distribution.inspect);
    if (version)
    {
        editor_archives.emplace(index, ugs::Archive{archive, std::move(*version)});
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
        editor_builds.emplace(index, o.providers.editor_distribution.build(
                                         require_engine_root(o), unreal_project(o, plan.engine()),
                                         *step.build, *bundle, product, process, stop_if_cancelled,
                                         o.providers.editor_distribution.inspect));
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
