#include "render.hpp"
#include "render_names.hpp"
#include <models/json.hpp>
#include <ostream>

namespace dh::cli
{
namespace
{
using namespace application;

void print_notice(std::ostream &out, std::ostream &error, RunNotice notice)
{
    switch (notice)
    {
    case RunNotice::EnvironmentBlocked:
        error << "The workflow environment is not ready for execution\n";
        break;
    case RunNotice::UnsupportedPreparation:
        out << "Preparing dependencies requires Windows x64\n";
        break;
    case RunNotice::StandardWorkerRequired:
        error << "Run Unreal source workflows from a standard worker. "
                 "Use --managed-setup-only for the administrator phase.\n";
        break;
    case RunNotice::SetupWorkflowRequired:
        out << "Managed machine setup requires a selected source workflow with a leading setup step.\n";
        break;
    case RunNotice::AdministratorRequired:
        out << "Managed machine installation requires an already elevated administrator worker. "
               "Use --managed-setup-only on the authorized worker.\n";
        break;
    case RunNotice::IsolatedSetupRequired:
        out << "Use --managed-setup-only to isolate the administrator phase from project execution.\n";
        break;
    case RunNotice::AlreadyPrepared:
        out << "Managed machine prerequisites are already satisfied.\n";
        break;
    case RunNotice::MachinePrerequisitesVerified:
        out << "Managed prerequisites verified. Rerun from a standard worker without "
               "--managed-setup-only.\n";
        break;
    }
}

void print_run_path(std::ostream &out, std::ostream &error, const RunPath &event)
{
    switch (event.kind)
    {
    case RunPathKind::OperationOutput:
        out << rendered_name(operation_name(event.operation)) << " -> " << event.path << std::endl;
        break;
    case RunPathKind::PublicationReceipt:
    case RunPathKind::UgsArchive:
        out << rendered_name(operation_name(event.operation)) << " -> " << event.path << '\n';
        break;
    case RunPathKind::SourceToolsPreparation:
        out << "Preparing Unreal source engine tools -> " << event.path << std::endl;
        break;
    case RunPathKind::VerifiedEnvironment:
        out << "Environment verified: " << event.path << '\n';
        break;
    case RunPathKind::Success:
        out << "Succeeded: " << event.path << '\n';
        break;
    case RunPathKind::ArchiveCleanupPending:
        error << "Archive committed; disposable ZIP cleanup is pending: " << event.path << '\n';
        break;
    }
}

void print_archive_export(std::ostream &out, const ArchiveExportReport &archive)
{
    const auto path = archive.path.u8string();
    out << "{\"action\":\"export_zip\",\"package_step\":" << archive.package_step
        << ",\"path\":" << json_string(std::string(path.begin(), path.end()))
        << ",\"bytes\":" << archive.bytes << ",\"sha256\":" << json_string(archive.sha256)
        << ",\"content_sha256\":" << json_string(archive.content_sha256);
    if (archive.content_policy)
    {
        out << ",\"content_policy\":" << artifacts::content_qualification_json(*archive.content_policy);
    }

    out << "}\n";
}
} // namespace

application::RunReports run_reports(std::ostream &out, std::ostream &error)
{
    return {
        .environment = [&out](const auto &plan) { print_environment(out, plan, false); },
        .source = [&out](const auto &source) { print_project_source(out, source, false); },
        .machine_install = [&out](const auto &action,
                                  const auto &result) { print_machine_install(out, action, result); },
        .notice = [&out, &error](RunNotice event) { print_notice(out, error, event); },
        .path = [&out, &error](const RunPath &event) { print_run_path(out, error, event); },
        .failed =
            [&error](Operation operation) {
                error << rendered_name(operation_name(operation)) << " failed\n";
            },
        .verify_retained_bundle =
            [&out](Operation operation) {
                out << rendered_name(operation_name(operation)) << " -> verify retained UGS Editor bundle"
                    << std::endl;
            },
        .archive = [&out](const auto &archive) { print_archive_export(out, archive); },
    };
}
} // namespace dh::cli
