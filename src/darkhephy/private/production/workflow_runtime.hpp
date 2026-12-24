#pragma once

#include "production/commands.hpp"
#include <application/publication_policy.hpp>
#include <result/result.hpp>
#include <unreal/targets.hpp>

namespace dh::production
{
namespace fs = std::filesystem;

struct WorkflowOptions
{
    const fs::path &file;
    std::string_view name;
    const fs::path &engine;
    fs::path out{};
    bool detailed_environment = false;
    bool managed_setup_only = false;
    application::RunReports report{};
    std::optional<source_control::GitWorkspace> git_workspace{};
    Providers providers{};
    std::optional<provisioning::MachineInstallResult> *recovery = nullptr;
};

inline Error filesystem_failure(std::string_view action, const fs::path &path, std::error_code status)
{
    return {ErrorCode::IoFailure, fs::filesystem_error(std::string(action), path, status).what()};
}

inline Result<fs::path> resolve_workflow_path(const fs::path &path,
                                              fs::path (*resolve)(const fs::path &, std::error_code &),
                                              std::string_view action)
{
    std::error_code status;
    auto value = resolve(path, status);
    if (status)
    {
        return Result<fs::path>::failure(filesystem_failure(action, path, status));
    }

    return Result<fs::path>::success(std::move(value));
}

inline Result<bool> filesystem_test(const fs::path &path, bool (*test)(const fs::path &, std::error_code &))
{
    std::error_code status;
    const auto matches = test(path, status);
    if (status && status != std::errc::no_such_file_or_directory && status != std::errc::not_a_directory)
    {
        return Result<bool>::failure(filesystem_failure("status", path, status));
    }

    return Result<bool>::success(matches);
}

struct InstalledUnreal
{
    fs::path project;
    UnrealTools tools;
};

Result<fs::path> engine_root(const WorkflowOptions &);
Result<fs::path> require_engine_root(const WorkflowOptions &);
Result<fs::path> unreal_project(const WorkflowOptions &, const EngineResource &);
const ResolvedEditorBundle *ugs_build(std::span<const ResolvedStep>, size_t ordinal);
Result<InstalledUnreal> locate_unreal(const WorkflowOptions &, const EngineResource &, HostTarget,
                                      std::span<const ResolvedStep>);
Result<EnvironmentInspection> inspect_workflow_environment(
    const WorkflowOptions &, const Definition &, const WorkflowEnvironment &, bool, bool source_setup = false,
    const UnrealEngineLifecycle *source_engine = nullptr,
    std::span<const EngineSetupAction> checkout_actions = {});
std::vector<Operation> unreal_step_operations(std::span<const ResolvedStep> steps);
Result<std::string> source_operation_blocker(const UnrealEngineLifecycle &, std::span<const ResolvedStep>);
Result<EngineAdapter> workflow_adapter(const WorkflowOptions &, const Definition &, HostTarget);
Result<void> revalidate_capabilities(const ResolvedPlan &, const EngineAdapter &);

Result<void> check_stop();
application::Outcome machine_outcome(provisioning::MachineInstallOutcome);
Result<void> record_machine_recovery(const WorkflowOptions &, provisioning::MachineInstallResult);
FindPreparation preparation_preview(OperatorProfile &);
Result<void> require_machine_recovery_clear(const WorkflowOptions &);
Result<EnvironmentInspection> inspect_source_handoff(const WorkflowOptions &, const Definition &,
                                                     const ResolvedPlan &, const UnrealEngineLifecycle &);
inline constexpr auto ugs_resume_receipt = "DARKHEPHY_UGS_RESUME_RECEIPT";
inline constexpr auto ugs_resume_sha256 = "DARKHEPHY_UGS_RESUME_SHA256";
Result<void> record_perforce_publication(const Providers &, const ArchiveBinding &,
                                         const artifacts::ZipExport &, const artifacts::ArchiveVersion &,
                                         const fs::path &, const application::RunReports &);
inline constexpr auto step_directory_prefix = "step-";
Result<application::Outcome> run_machine_setup(const WorkflowOptions &, const Definition &,
                                               const ResolvedPlan &, const OperatorProfile &,
                                               const UnrealEngineLifecycle *);
Result<application::Outcome> run_ugs_application(const WorkflowOptions &, const ResolvedPlan &);
Result<application::Outcome> run(const WorkflowOptions &, const Definition &, const ResolvedPlan &,
                                 const Destinations &, const OperatorProfile &,
                                 const UnrealEngineLifecycle *);
Result<std::optional<std::string>> public_environment(std::string_view);
} // namespace dh::production
