#include <algorithm>
#include <application/workflow_use_cases.hpp>
#include <result/throwing_boundary.hpp>
#include <stdexcept>

namespace dh::application
{
namespace
{
Definition load_definition(const DefinitionRequest &request, const DefinitionPorts &ports, bool structural)
{
    auto file = dh::legacy::value_or_throw(
        dh::parse(ports.read(request.file), request.file, {request.inputs, ports.environment, structural}));
    ports.validate_engine_inputs(file, request.file);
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

WorkflowReport resolve_workflow(const Definition &file, std::string_view name, WorkflowUse use,
                                const WorkflowPorts &ports, bool archive)
{
    if (archive)
    {
        auto plan = dh::legacy::value_or_throw(
            dh::plan(file, name, ports.adapters, ports.host, {.policy = ports.policy}));
        const auto blocked = use == WorkflowUse::Doctor && environment_unready(plan.environment());
        return {std::move(plan), {}, blocked ? Outcome::Blocked : Outcome::Complete};
    }

    auto observed = ports.observe_workflow(file, use);
    observed.options.policy = ports.policy;
    if (use == WorkflowUse::Doctor)
    {
        observed.options.scope = PlanningScope::Workflow;
    }

    WorkflowReport report{dh::legacy::value_or_throw(dh::plan(file, name, std::span(&observed.adapter, 1),
                                                              ports.host, observed.options)),
                          std::move(observed.source), Outcome::Complete, std::move(observed.git_workspace)};
    if (environment_unready(report.plan.environment()) || source_required(report))
    {
        report.outcome = Outcome::Blocked;
    }

    return report;
}

WorkflowReport preview(const Definition &file, std::string_view name, WorkflowUse use,
                       const WorkflowPorts &ports)
{
    const auto archive = independent_archive(file, name);
    auto report = resolve_workflow(file, name, use, ports, archive);
    if (!archive && !(use == WorkflowUse::Doctor && file.edition == DefinitionEdition::Format1))
    {
        ports.authorize_publication(file, &report.plan, PublicationUse::Preview);
    }

    return report;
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

CheckReport check(const DefinitionRequest &request, const WorkflowPorts &ports)
{
    const auto file = load_definition(request, ports.definition, true);
    dh::legacy::value_or_throw(validate_bindings(file, ports.host, ports.policy));
    ports.authorize_publication(file, nullptr, PublicationUse::Check);
    dh::legacy::value_or_throw(
        resolve_adapter(ports.adapters, file.engine.provider, file.engine.provider_source));

    CheckReport report;
    for (const auto &[name, pipeline] : file.pipelines)
    {
        size_t index = 0;
        for (const auto &step : pipeline.steps)
        {
            ++index;
            if (const auto &reference = step.package.content_policy)
            {
                report.content_policies.push_back(
                    {name, index, step.package.scenes.has_value(),
                     dh::legacy::value_or_throw(resolve_content_policy(file, reference))});
            }
        }
    }

    return report;
}

DoctorReport doctor(const WorkflowRequest &request, const WorkflowPorts &ports)
{
    const auto file = load_definition(request.definition, ports.definition, false);
    if (request.workflow.empty())
    {
        dh::legacy::value_or_throw(validate_bindings(file, ports.host, ports.policy));
        dh::legacy::value_or_throw(
            resolve_adapter(ports.adapters, file.engine.provider, file.engine.provider_source));
        return ports.inspect_project(file);
    }

    return preview(file, request.workflow, WorkflowUse::Doctor, ports);
}

WorkflowReport plan(const WorkflowRequest &request, const WorkflowPorts &ports)
{
    const auto file = load_definition(request.definition, ports.definition, false);
    return preview(file, request.workflow, WorkflowUse::Plan, ports);
}

Outcome run(const WorkflowRequest &request, bool managed_setup_only, const WorkflowPorts &ports,
            const ExecutionPort &execution)
{
    const auto file = load_definition(request.definition, ports.definition, false);
    dh::legacy::value_or_throw(require_content_policy_execution_supported(file, request.workflow));
    const auto archive = independent_archive(file, request.workflow);
    const auto report = resolve_workflow(file, request.workflow, WorkflowUse::Run, ports, archive);
    if (archive)
    {
        return execution.execute(file, report.plan, ExecutionMode::IndependentArchive);
    }

    if (source_required(report))
    {
        throw std::runtime_error(report.source->diagnostic);
    }

    if (managed_setup_only || !report.plan.environment().machine_installs.empty())
    {
        return execution.execute(file, report.plan, ExecutionMode::ManagedSetup);
    }

    const auto worker = execution.require_worker();
    if (worker != Outcome::Complete)
    {
        return worker;
    }

    ports.authorize_publication(file, &report.plan, PublicationUse::Run);
    return execution.execute(file, report.plan, ExecutionMode::Workflow);
}

execution::Result execute_workflow(const ResolvedPlan &plan, const execution::Effects &effects)
{
    return execution::execute(plan, effects);
}
} // namespace dh::application
