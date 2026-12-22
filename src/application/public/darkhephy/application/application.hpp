#pragma once
#include "darkhephy/language/language.hpp"
#include "darkhephy/workflow/workflow.hpp"
#include <darkhephy/execution/execution.hpp>
#include <darkhephy/source_evidence/source_query.hpp>
#include <darkhephy/source_evidence/source_snapshot.hpp>
#include <variant>

namespace dh::application
{
namespace fs = std::filesystem;

enum class OutputWrite
{
    Complete,
    CannotCreate,
    Incomplete,
};

struct InitRequest
{
    fs::path file;
    fs::path project;
};

struct InitFiles
{
    std::function<bool(const fs::path &)> exists;
    std::function<fs::path(const fs::path &)> discover_project;
    std::function<bool(const fs::path &)> is_project;
    std::function<fs::path(const fs::path &, const fs::path &)> relative;
    std::function<OutputWrite(const fs::path &, std::string_view)> create;
};

fs::path init(const InitRequest &request, const InitFiles &files);

struct UgsConfigRequest
{
    fs::path config;
    fs::path output;
    std::string_view depot_project;
    std::string_view editor_archive;
    bool modern;
};

struct UgsConfigPorts
{
    std::function<std::string(const fs::path &)> read;
    std::function<std::string(std::string_view, const UgsConfigRequest &)> configure;
    std::function<bool(const fs::path &)> is_regular_file;
    std::function<OutputWrite(const fs::path &, std::string_view)> create;
};

std::optional<std::string> ugs_config(const UgsConfigRequest &request, const UgsConfigPorts &ports);

struct DefinitionRequest
{
    fs::path file;
    std::map<std::string, std::string, std::less<>> inputs;
};

struct DefinitionPorts
{
    std::function<std::string(const fs::path &)> read;
    std::function<std::optional<std::string>(std::string_view)> environment;
    std::function<void(const Definition &, const fs::path &)> validate_engine_inputs;
};

struct WorkflowRequest
{
    DefinitionRequest definition;
    std::string_view workflow;
};

enum class Outcome
{
    Complete,
    Failed,
    Blocked,
    RestartRequired,
};

struct ContentPolicyReport
{
    std::string workflow;
    size_t step;
    bool has_scenes;
    std::optional<ResolvedContentPolicy> policy;
};

struct CheckReport
{
    std::vector<ContentPolicyReport> content_policies;
};

enum class WorkflowUse
{
    Doctor,
    Plan,
    Run,
};

enum class PublicationUse
{
    Check,
    Preview,
    Run,
};

struct WorkflowPlanning
{
    EngineAdapter adapter;
    PlanningOptions options;
    std::optional<SourceSnapshot> source;
    std::optional<GitWorkspace> git_workspace{};
};

struct ProjectReport
{
    fs::path project;
    std::optional<SourceSnapshot> source;
    Outcome outcome;
    std::optional<GitWorkspace> git_workspace{};
};

struct WorkflowPorts
{
    DefinitionPorts definition;
    HostTarget host;
    PlanningPolicy policy;
    std::span<const EngineAdapter> adapters;
    std::function<void(const Definition &, const ResolvedPlan *, PublicationUse)> authorize_publication;
    std::function<WorkflowPlanning(const Definition &, WorkflowUse)> observe_workflow;
    std::function<ProjectReport(const Definition &)> inspect_project;
};

enum class ExecutionMode
{
    Workflow,
    IndependentArchive,
    ManagedSetup,
};

struct ExecutionPort
{
    std::function<Outcome()> require_worker;
    std::function<Outcome(const Definition &, const ResolvedPlan &, ExecutionMode)> execute;
};

struct WorkflowReport
{
    ResolvedPlan plan;
    std::optional<SourceSnapshot> source;
    Outcome outcome;
    std::optional<GitWorkspace> git_workspace{};
};

using DoctorReport = std::variant<ProjectReport, WorkflowReport>;

bool environment_unready(const EnvironmentPlan &environment);
CheckReport check(const DefinitionRequest &request, const WorkflowPorts &ports);
std::vector<environment::Recipe> workflow_environment_recipes(const Definition &file);
DoctorReport doctor(const WorkflowRequest &request, const WorkflowPorts &ports);
WorkflowReport plan(const WorkflowRequest &request, const WorkflowPorts &ports);
Outcome run(const WorkflowRequest &request, bool managed_setup_only, const WorkflowPorts &ports,
            const ExecutionPort &execution);
execution::Result execute_workflow(const ResolvedPlan &plan, const execution::Effects &effects);
} // namespace dh::application
