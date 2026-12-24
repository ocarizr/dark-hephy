#pragma once

#include "production/commands.hpp"
#include <application/publication_policy.hpp>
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
};

struct InstalledUnreal
{
    fs::path project;
    UnrealTools tools;
};

fs::path engine_root(const WorkflowOptions &);
fs::path require_engine_root(const WorkflowOptions &);
fs::path unreal_project(const WorkflowOptions &, const EngineResource &);
const ResolvedEditorBundle *ugs_build(std::span<const ResolvedStep>, size_t ordinal);
InstalledUnreal locate_unreal(const WorkflowOptions &, const EngineResource &, HostTarget,
                              std::span<const ResolvedStep>);
EnvironmentInspection inspect_workflow_environment(const WorkflowOptions &, const Definition &,
                                                   const WorkflowEnvironment &, bool,
                                                   bool source_setup = false,
                                                   const UnrealEngineLifecycle *source_engine = nullptr,
                                                   std::span<const EngineSetupAction> checkout_actions = {});
std::vector<Operation> unreal_step_operations(std::span<const ResolvedStep> steps);
std::string source_operation_blocker(const UnrealEngineLifecycle &, std::span<const ResolvedStep>);
EngineAdapter workflow_adapter(const WorkflowOptions &, const Definition &, HostTarget);
void revalidate_capabilities(const ResolvedPlan &, const EngineAdapter &);

Result<void> check_stop();
void stop_if_cancelled();
FindPreparation preparation_preview(OperatorProfile &);
void require_machine_recovery_clear();
EnvironmentInspection inspect_source_handoff(const WorkflowOptions &, const Definition &,
                                             const ResolvedPlan &, const UnrealEngineLifecycle &);
inline constexpr auto ugs_resume_receipt = "DARKHEPHY_UGS_RESUME_RECEIPT";
inline constexpr auto ugs_resume_sha256 = "DARKHEPHY_UGS_RESUME_SHA256";
void record_perforce_publication(const Providers &, const ArchiveBinding &, const artifacts::ZipExport &,
                                 const artifacts::ArchiveVersion &, const fs::path &,
                                 const application::RunReports &);
inline constexpr auto step_directory_prefix = "step-";
application::Outcome run_machine_setup(const WorkflowOptions &, const Definition &, const ResolvedPlan &,
                                       const OperatorProfile &, const UnrealEngineLifecycle *);
application::Outcome run_ugs_application(const WorkflowOptions &, const ResolvedPlan &);
application::Outcome run(const WorkflowOptions &, const Definition &, const ResolvedPlan &,
                         const Destinations &, const OperatorProfile &, const UnrealEngineLifecycle *);
std::optional<std::string> public_environment(std::string_view);
} // namespace dh::production
