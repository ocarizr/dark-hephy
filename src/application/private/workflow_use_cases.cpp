#include <algorithm>
#include <application/workflow_use_cases.hpp>

namespace dh::application
{
namespace
{
Result<Definition> load_definition(const DefinitionRequest &request, const DefinitionPorts &ports,
                                   bool structural)
{
    auto text = ports.read(request.file);
    if (auto *error = text.error_if())
    {
        return Result<Definition>::failure(std::move(*error));
    }

    auto file = dh::parse(*text.value_if(), request.file, {request.inputs, ports.environment, structural});
    if (!file)
    {
        return file;
    }

    auto validated = ports.validate_engine_inputs(*file.value_if(), request.file);
    if (auto *error = validated.error_if())
    {
        return Result<Definition>::failure(std::move(*error));
    }

    return file;
}

bool independent_archive(const Definition &file, std::string_view name)
{
    const auto pipeline = file.pipelines.find(name);
    return pipeline != file.pipelines.end() && !pipeline->second.steps.empty() &&
           pipeline->second.steps.front().ugs_update.has_value();
}

bool source_required(const WorkflowReport &report)
{
    return report.source && report.source->state != SourceSnapshotState::Verified &&
           std::ranges::any_of(report.plan.steps(), [](const auto &step) {
               return step.operation == Operation::Package && step.package.strict.value_or(false);
           });
}

Result<WorkflowReport> resolve_archive(const Definition &file, std::string_view name, WorkflowUse use,
                                       const WorkflowPorts &ports)
{
    auto plan = dh::plan(file, name, ports.adapters, ports.host, {.policy = ports.policy});
    if (auto *error = plan.error_if())
    {
        return Result<WorkflowReport>::failure(std::move(*error));
    }

    const auto blocked = use == WorkflowUse::Doctor && environment_unready(plan.value_if()->environment());
    return Result<WorkflowReport>::success(
        WorkflowReport{std::move(*plan.value_if()), {}, blocked ? Outcome::Blocked : Outcome::Complete});
}

Result<WorkflowReport> resolve_workflow(const Definition &file, std::string_view name, WorkflowUse use,
                                        const WorkflowPorts &ports, bool archive)
{
    if (archive)
    {
        return resolve_archive(file, name, use, ports);
    }

    auto observation = ports.observe_workflow(file, use);
    if (auto *error = observation.error_if())
    {
        return Result<WorkflowReport>::failure(std::move(*error));
    }

    auto &observed = *observation.value_if();
    observed.options.policy = ports.policy;
    if (use == WorkflowUse::Doctor)
    {
        observed.options.scope = PlanningScope::Workflow;
    }

    auto plan = dh::plan(file, name, std::span(&observed.adapter, 1), ports.host, observed.options);
    if (auto *error = plan.error_if())
    {
        return Result<WorkflowReport>::failure(std::move(*error));
    }

    WorkflowReport report{std::move(*plan.value_if()), std::move(observed.source), Outcome::Complete,
                          std::move(observed.git_workspace)};
    if (environment_unready(report.plan.environment()) || source_required(report))
    {
        report.outcome = Outcome::Blocked;
    }

    return Result<WorkflowReport>::success(std::move(report));
}

Result<WorkflowReport> preview(const Definition &file, std::string_view name, WorkflowUse use,
                               const WorkflowPorts &ports)
{
    const auto archive = independent_archive(file, name);
    auto report = resolve_workflow(file, name, use, ports, archive);
    if (!report)
    {
        return report;
    }

    if (!archive && !(use == WorkflowUse::Doctor && file.edition == DefinitionEdition::Format1))
    {
        auto authorized =
            ports.authorize_publication(file, &report.value_if()->plan, PublicationUse::Preview);
        if (auto *error = authorized.error_if())
        {
            return Result<WorkflowReport>::failure(std::move(*error));
        }
    }

    return report;
}

Result<CheckReport> content_policy_report(const Definition &file)
{
    CheckReport report;
    for (const auto &[name, pipeline] : file.pipelines)
    {
        size_t index = 0;
        for (const auto &step : pipeline.steps)
        {
            ++index;
            if (const auto &reference = step.package.content_policy)
            {
                auto policy = resolve_content_policy(file, reference);
                if (auto *error = policy.error_if())
                {
                    return Result<CheckReport>::failure(std::move(*error));
                }

                report.content_policies.push_back(
                    {name, index, step.package.scenes.has_value(), std::move(*policy.value_if())});
            }
        }
    }

    return Result<CheckReport>::success(std::move(report));
}

Result<DoctorReport> inspect_project(const Definition &file, const WorkflowPorts &ports)
{
    auto bound = validate_bindings(file, ports.host, ports.policy);
    if (auto *error = bound.error_if())
    {
        return Result<DoctorReport>::failure(std::move(*error));
    }

    auto adapter = resolve_adapter(ports.adapters, file.engine.provider, file.engine.provider_source);
    if (auto *error = adapter.error_if())
    {
        return Result<DoctorReport>::failure(std::move(*error));
    }

    auto report = ports.inspect_project(file);
    if (auto *error = report.error_if())
    {
        return Result<DoctorReport>::failure(std::move(*error));
    }

    return Result<DoctorReport>::success(std::move(*report.value_if()));
}
} // namespace

std::vector<environment::Recipe> workflow_environment_recipes(const Definition &file)
{
    return dh::environment_recipes(file);
}

bool environment_unready(const EnvironmentPlan &environment)
{
    return environment.status == EnvironmentPlanStatus::Blocked ||
           environment.status == EnvironmentPlanStatus::Unknown;
}

Result<CheckReport> check(const DefinitionRequest &request, const WorkflowPorts &ports)
{
    auto loaded = load_definition(request, ports.definition, true);
    if (auto *error = loaded.error_if())
    {
        return Result<CheckReport>::failure(std::move(*error));
    }

    const auto &file = *loaded.value_if();
    auto bound = validate_bindings(file, ports.host, ports.policy);
    if (auto *error = bound.error_if())
    {
        return Result<CheckReport>::failure(std::move(*error));
    }

    auto authorized = ports.authorize_publication(file, nullptr, PublicationUse::Check);
    if (auto *error = authorized.error_if())
    {
        return Result<CheckReport>::failure(std::move(*error));
    }

    auto adapter = resolve_adapter(ports.adapters, file.engine.provider, file.engine.provider_source);
    if (auto *error = adapter.error_if())
    {
        return Result<CheckReport>::failure(std::move(*error));
    }

    return content_policy_report(file);
}

Result<DoctorReport> doctor(const WorkflowRequest &request, const WorkflowPorts &ports)
{
    auto file = load_definition(request.definition, ports.definition, false);
    if (auto *error = file.error_if())
    {
        return Result<DoctorReport>::failure(std::move(*error));
    }

    if (request.workflow.empty())
    {
        return inspect_project(*file.value_if(), ports);
    }

    auto report = preview(*file.value_if(), request.workflow, WorkflowUse::Doctor, ports);
    if (auto *error = report.error_if())
    {
        return Result<DoctorReport>::failure(std::move(*error));
    }

    return Result<DoctorReport>::success(std::move(*report.value_if()));
}

Result<WorkflowReport> plan(const WorkflowRequest &request, const WorkflowPorts &ports)
{
    auto file = load_definition(request.definition, ports.definition, false);
    if (auto *error = file.error_if())
    {
        return Result<WorkflowReport>::failure(std::move(*error));
    }

    return preview(*file.value_if(), request.workflow, WorkflowUse::Plan, ports);
}

Result<Outcome> run(const WorkflowRequest &request, bool managed_setup_only, const WorkflowPorts &ports,
                    const ExecutionPort &execution)
{
    auto loaded = load_definition(request.definition, ports.definition, false);
    if (auto *error = loaded.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    const auto &file = *loaded.value_if();
    auto supported = require_content_policy_execution_supported(file, request.workflow);
    if (auto *error = supported.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    const auto archive = independent_archive(file, request.workflow);
    auto resolved = resolve_workflow(file, request.workflow, WorkflowUse::Run, ports, archive);
    if (auto *error = resolved.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    const auto &report = *resolved.value_if();
    if (archive)
    {
        return execution.execute(file, report.plan, ExecutionMode::IndependentArchive);
    }

    if (source_required(report))
    {
        return Result<Outcome>::failure({ErrorCode::Unavailable, report.source->diagnostic});
    }

    if (managed_setup_only || !report.plan.environment().machine_installs.empty())
    {
        return execution.execute(file, report.plan, ExecutionMode::ManagedSetup);
    }

    auto worker = execution.require_worker();
    if (!worker || *worker.value_if() != Outcome::Complete)
    {
        return worker;
    }

    auto authorized = ports.authorize_publication(file, &report.plan, PublicationUse::Run);
    if (auto *error = authorized.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    return execution.execute(file, report.plan, ExecutionMode::Workflow);
}

execution::Result execute_workflow(const ResolvedPlan &plan, const execution::Effects &effects)
{
    return execution::execute(plan, effects);
}
} // namespace dh::application
