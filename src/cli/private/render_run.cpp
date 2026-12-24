#include "render.hpp"
#include "render_names.hpp"
#include <iomanip>
#include <models/json.hpp>
#include <ostream>

namespace dh::cli
{
namespace
{
using namespace application;

Result<std::string_view> machine_outcome_name(provisioning::MachineInstallOutcome outcome)
{
    using enum provisioning::MachineInstallOutcome;
    switch (outcome)
    {
    case Installed:
        return Result<std::string_view>::success("installed");
    case Reused:
        return Result<std::string_view>::success("reused");
    case RestartRequired:
        return Result<std::string_view>::success("restart_required");
    case Failed:
        return Result<std::string_view>::success("failed");
    case Cancelled:
        return Result<std::string_view>::success("cancelled");
    case Interrupted:
        return Result<std::string_view>::success("interrupted");
    }

    return Result<std::string_view>::failure(
        {ErrorCode::InvalidState, "Unknown managed machine installation outcome"});
}

Result<std::string_view> machine_recovery_name(provisioning::MachineRecoveryState state)
{
    using enum provisioning::MachineRecoveryState;
    switch (state)
    {
    case Installing:
        return Result<std::string_view>::success("installing_or_interrupted");
    case Partial:
        return Result<std::string_view>::success("partial");
    case CancelledInstall:
        return Result<std::string_view>::success("cancelled");
    case Restart:
        return Result<std::string_view>::success("restart_pending");
    }

    return Result<std::string_view>::failure(
        {ErrorCode::InvalidState, "Unknown managed machine recovery state"});
}

void print_notice(std::ostream &out, std::ostream &diagnostics, RunNotice notice)
{
    switch (notice)
    {
    case RunNotice::EnvironmentBlocked:
        diagnostics << "The workflow environment is not ready for execution\n";
        break;
    case RunNotice::UnsupportedPreparation:
        out << "Preparing dependencies requires Windows x64\n";
        break;
    case RunNotice::StandardWorkerRequired:
        diagnostics << "Run Unreal source workflows from a standard worker. "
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

Result<void> print_run_path(std::ostream &out, std::ostream &diagnostics, const RunPath &event)
{
    auto path = native_display_path(event.path);
    if (auto *error = path.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    switch (event.kind)
    {
    case RunPathKind::OperationOutput:
    case RunPathKind::PublicationReceipt:
    case RunPathKind::UgsArchive: {
        auto operation = operation_name(event.operation);
        if (auto *failure = operation.error_if())
        {
            return Result<void>::failure(std::move(*failure));
        }

        out << *operation.value_if() << " -> " << std::quoted(*path.value_if()) << '\n';
        if (event.kind == RunPathKind::OperationOutput)
        {
            out.flush();
        }

        break;
    }
    case RunPathKind::SourceToolsPreparation:
        out << "Preparing Unreal source engine tools -> " << std::quoted(*path.value_if()) << std::endl;
        break;
    case RunPathKind::VerifiedEnvironment:
        out << "Environment verified: " << std::quoted(*path.value_if()) << '\n';
        break;
    case RunPathKind::Success:
        out << "Succeeded: " << std::quoted(*path.value_if()) << '\n';
        break;
    case RunPathKind::ArchiveCleanupPending:
        diagnostics << "Archive committed; disposable ZIP cleanup is pending: "
                    << std::quoted(*path.value_if()) << '\n';
        break;
    }

    return output_status(event.kind == RunPathKind::ArchiveCleanupPending ? diagnostics : out);
}

Result<void> print_archive_export(std::ostream &out, const ArchiveExportReport &archive)
{
    auto path = display_path(archive.path, false);
    if (auto *failure = path.error_if())
    {
        return Result<void>::failure(std::move(*failure));
    }

    out << "{\"action\":\"export_zip\",\"package_step\":" << archive.package_step
        << ",\"path\":" << json_string(*path.value_if()) << ",\"bytes\":" << archive.bytes
        << ",\"sha256\":" << json_string(archive.sha256)
        << ",\"content_sha256\":" << json_string(archive.content_sha256);
    if (archive.content_policy)
    {
        out << ",\"content_policy\":" << artifacts::content_qualification_json(*archive.content_policy);
    }

    out << "}\n";
    return output_status(out);
}
} // namespace

Result<void> print_machine_result(std::ostream &out, const provisioning::MachineInstallResult &result)
{
    using dh::json_string;
    auto outcome_name = machine_outcome_name(result.outcome);
    if (auto *error = outcome_name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    out << ",\"outcome\":" << json_string(*outcome_name.value_if());
    if (result.recovery)
    {
        auto recovery_name = machine_recovery_name(*result.recovery);
        if (auto *error = recovery_name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        out << ",\"recovery_state\":" << json_string(*recovery_name.value_if());
    }

    if (result.exit_code)
    {
        out << ",\"exit_code\":" << *result.exit_code;
    }

    if (!result.reason.empty())
    {
        out << ",\"reason\":" << json_string(result.reason);
    }

    if (result.verified)
    {
        if (result.verified->version)
        {
            out << ",\"observed_version\":"
                << json_string(environment::version_text(*result.verified->version));
        }

        out << ",\"observation\":" << json_string(result.verified->detail);
    }

    if (!result.diagnostics.empty())
    {
        out << ",\"diagnostics\":" << json_string(result.diagnostics);
    }

    out << "}\n";

    return output_status(out);
}

Result<void> print_machine_install(std::ostream &out, const provisioning::MachineInstallAction &action,
                                   const provisioning::MachineInstallResult &result)
{
    using dh::json_string;
    out << "{\"action\":\"install_machine_prerequisite\",\"recipe\":" << json_string(action.recipe)
        << ",\"component\":" << json_string(provisioning::component_name(action.install.scope.component))
        << ",\"revision\":" << json_string(std::to_string(action.install.scope.revision))
        << ",\"requested_version\":" << json_string(environment::version_text(action.install.version))
        << ",\"sha256\":" << json_string(action.install.payload.sha256);
    if (!action.install.layout_sha256.empty())
    {
        out << ",\"layout_sha256\":" << json_string(action.install.layout_sha256);
    }

    auto print_machine_result_result = print_machine_result(out, result);
    if (auto *error = print_machine_result_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return output_status(out);
}

application::RunReports run_reports(std::ostream &out, std::ostream &diagnostics)
{
    return {
        .environment = [&out](const auto &plan) { return print_environment(out, plan, false); },
        .source = [&out](const auto &source) { return print_project_source(out, source, false); },
        .machine_install = [&out](const auto &action,
                                  const auto &result) { return print_machine_install(out, action, result); },
        .notice =
            [&out, &diagnostics](RunNotice event) {
                print_notice(out, diagnostics, event);
                return output_status(out ? diagnostics : out);
            },
        .path = [&out,
                 &diagnostics](const RunPath &event) { return print_run_path(out, diagnostics, event); },
        .failed =
            [&diagnostics](Operation operation) {
                auto name = operation_name(operation);
                if (auto *failure = name.error_if())
                {
                    return Result<void>::failure(std::move(*failure));
                }

                diagnostics << *name.value_if() << " failed\n";
                return output_status(diagnostics);
            },
        .verify_retained_bundle =
            [&out](Operation operation) {
                auto name = operation_name(operation);
                if (auto *failure = name.error_if())
                {
                    return Result<void>::failure(std::move(*failure));
                }

                out << *name.value_if() << " -> verify retained UGS Editor bundle" << std::endl;
                return output_status(out);
            },
        .archive = [&out](const auto &archive) { return print_archive_export(out, archive); },
        .machine_recovery =
            [&out](const auto &result) {
                out << "{\"action\":\"managed_machine_recovery\",\"scope\":\"machine\"";
                return print_machine_result(out, result);
            },
    };
}
} // namespace dh::cli
