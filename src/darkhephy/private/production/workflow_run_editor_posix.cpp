#include "production/workflow_run.hpp"

namespace dh::production
{
void wire_ugs_engine(ugs::EditorPorts &, ugs::ApplicationPorts &)
{
}

Result<int> WorkflowRun::publish_editor_archive(const ArchiveBinding &, size_t)
{
    return Result<int>::failure({ErrorCode::InvalidState, "Perforce archive publication requires Windows"});
}

Result<int> WorkflowRun::perform_editor(execution::Step &)
{
    return Result<int>::failure({ErrorCode::InvalidState, "UGS Editor bundles require Windows x64"});
}

Result<std::optional<int>> WorkflowRun::perform_editor_build(execution::Step &)
{
    return Result<std::optional<int>>::success();
}

Result<void> WorkflowRun::prepare_editor_resume()
{
    return Result<void>::success();
}

Result<application::Outcome> run_ugs_application(const WorkflowOptions &, const ResolvedPlan &)
{
    return Result<application::Outcome>::failure(
        {ErrorCode::Unavailable, "UGS application updates require Windows x64"});
}
} // namespace dh::production
