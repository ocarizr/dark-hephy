#pragma once
#include <execution/step_execution.hpp>
#include <language/definition_binding.hpp>
#include <result/result.hpp>
#include <source_evidence/query.hpp>
#include <source_evidence/snapshot.hpp>
#include <variant>
#include <workflow/planning.hpp>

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
    std::function<Result<bool>(const fs::path &)> exists;
    std::function<Result<fs::path>(const fs::path &)> discover_project;
    std::function<Result<bool>(const fs::path &)> is_project;
    std::function<Result<fs::path>(const fs::path &, const fs::path &)> relative;
    std::function<Result<OutputWrite>(const fs::path &, std::string_view)> create;
};

Result<fs::path> init(const InitRequest &request, const InitFiles &files);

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
    std::function<Result<std::string>(const fs::path &)> read;
    std::function<Result<std::string>(std::string_view, const UgsConfigRequest &)> configure;
    std::function<Result<bool>(const fs::path &)> is_regular_file;
    std::function<Result<OutputWrite>(const fs::path &, std::string_view)> create;
};

Result<std::optional<std::string>> ugs_config(const UgsConfigRequest &request, const UgsConfigPorts &ports);

struct DefinitionRequest
{
    fs::path file;
    std::map<std::string, std::string, std::less<>> inputs;
};

struct DefinitionPorts
{
    std::function<Result<std::string>(const fs::path &)> read;
    std::function<Result<std::optional<std::string>>(std::string_view)> environment;
    std::function<Result<void>(const Definition &, const fs::path &)> validate_engine_inputs;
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
    std::function<Result<void>(const Definition &, const ResolvedPlan *, PublicationUse)>
        authorize_publication;
    std::function<Result<WorkflowPlanning>(const Definition &, WorkflowUse)> observe_workflow;
    std::function<Result<ProjectReport>(const Definition &)> inspect_project;
};

enum class ExecutionMode
{
    Workflow,
    IndependentArchive,
    ManagedSetup,
};

struct ExecutionPort
{
    std::function<Result<Outcome>()> require_worker;
    std::function<Result<Outcome>(const Definition &, const ResolvedPlan &, ExecutionMode)> execute;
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
Result<CheckReport> check(const DefinitionRequest &request, const WorkflowPorts &ports);
std::vector<environment::Recipe> workflow_environment_recipes(const Definition &file);
Result<DoctorReport> doctor(const WorkflowRequest &request, const WorkflowPorts &ports);
Result<WorkflowReport> plan(const WorkflowRequest &request, const WorkflowPorts &ports);
Result<Outcome> run(const WorkflowRequest &request, bool managed_setup_only, const WorkflowPorts &ports,
                    const ExecutionPort &execution);
execution::Result execute_workflow(const ResolvedPlan &plan, const execution::Effects &effects);
} // namespace dh::application
