#pragma once

#include <application/workflow_use_cases.hpp>
#include <cstdint>
#include <provisioning/preparation.hpp>
#include <result/result.hpp>
#include <set>

namespace dh::application
{
struct EngineImportReport
{
    std::int64_t change;
    std::string attestation_sha256;
};

struct EngineLifecycleReport
{
    fs::path root;
    std::string distribution;
    std::string state;
    std::optional<unsigned> changelist;
    std::optional<std::string> source_revision;
    std::optional<EngineImportReport> perforce_import;
    std::optional<std::string> editor_build_id;
    fs::path project_files, editor, editor_command, build_tool, automation_tool;
    std::vector<fs::path> dotnet_hosts;
    std::string metadata_blocker, source_blocker, compile_blocker, launch_blocker, package_blocker;
};

struct PublicationReport
{
    std::map<std::string, fs::path, std::less<>> directories;
    std::set<std::string, std::less<>> http_stores;

    bool is_http(std::string_view store) const
    {
        return http_stores.contains(store);
    }
};

struct WorkflowCommand
{
    WorkflowRequest workflow;
    fs::path engine;
    bool detailed_environment = false;
};

enum class RunNotice
{
    EnvironmentBlocked,
    UnsupportedPreparation,
    StandardWorkerRequired,
    SetupWorkflowRequired,
    AdministratorRequired,
    IsolatedSetupRequired,
    AlreadyPrepared,
    MachinePrerequisitesVerified,
};

enum class RunPathKind
{
    OperationOutput,
    PublicationReceipt,
    UgsArchive,
    SourceToolsPreparation,
    VerifiedEnvironment,
    Success,
    ArchiveCleanupPending,
};

struct RunPath
{
    RunPathKind kind;
    fs::path path;
    Operation operation = Operation::Publish;
};

struct ArchiveExportReport
{
    size_t package_step;
    fs::path path;
    std::uint64_t bytes;
    std::string sha256;
    std::string content_sha256;
    std::optional<artifacts::ContentQualification> content_policy;
};

struct RunReports
{
    std::function<Result<void>(const EnvironmentPlan &)> environment;
    std::function<Result<void>(const SourceSnapshot &)> source;
    std::function<Result<void>(const provisioning::MachineInstallAction &,
                               const provisioning::MachineInstallResult &)>
        machine_install;
    std::function<Result<void>(RunNotice)> notice;
    std::function<Result<void>(const RunPath &)> path;
    std::function<Result<void>(Operation)> failed;
    std::function<Result<void>(Operation)> verify_retained_bundle;
    std::function<Result<void>(const ArchiveExportReport &)> archive;
    std::function<Result<void>(const provisioning::MachineInstallResult &)> machine_recovery;
};

struct RunCommand
{
    WorkflowRequest workflow;
    fs::path engine;
    fs::path output;
    bool setup_only = false;
    RunReports report{};
};

struct WorkflowPresentation
{
    WorkflowReport report;
    PublicationReport publication;
    std::optional<EngineLifecycleReport> engine;
    bool managed_install_authority = false;
};

struct ProjectPresentation
{
    ProjectReport report;
    EngineLifecycleReport engine;
};

using DoctorPresentation = std::variant<ProjectPresentation, WorkflowPresentation>;

struct Commands
{
    std::function<Result<fs::path>(const InitRequest &)> init;
    std::function<Result<CheckReport>(const DefinitionRequest &)> check;
    std::function<Result<DoctorPresentation>(const WorkflowCommand &)> doctor;
    std::function<Result<WorkflowPresentation>(const WorkflowCommand &)> plan;
    std::function<Result<Outcome>(const RunCommand &)> run;
    std::function<Result<std::optional<std::string>>(const UgsConfigRequest &)> ugs_config;
};

Result<void> add_input(DefinitionRequest &, std::string_view assignment);
Result<std::string_view> snapshot_state(const SourceSnapshot &);
bool has_qualified_build(std::span<const ResolvedStep>);
} // namespace dh::application
