#include "production/workflow_run.hpp"

namespace dh::production
{
void wire_ugs_engine(ugs::EditorPorts &, ugs::ApplicationPorts &)
{
}

int WorkflowRun::publish_editor_archive(const ArchiveBinding &, size_t)
{
    throw std::logic_error("Perforce archive publication requires Windows");
}

int WorkflowRun::perform_editor(execution::Step &)
{
    throw std::logic_error("UGS Editor bundles require Windows x64");
}

std::optional<int> WorkflowRun::perform_editor_build(execution::Step &)
{
    return std::nullopt;
}

void WorkflowRun::prepare_editor_resume()
{
}

application::Outcome run_ugs_application(const WorkflowOptions &, const ResolvedPlan &)
{
    throw std::runtime_error("UGS application updates require Windows x64");
}
} // namespace dh::production
