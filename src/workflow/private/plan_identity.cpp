#include "planning_context.hpp"
#include <algorithm>
#include <set>
#include <utility>

namespace dh
{
ResolvedPlan::ResolvedPlan(std::string_view workflow, const EngineResource &engine, HostTarget host)
    : workflow_name(workflow), engine_resource(engine), build_host(host)
{
}

const std::string &ResolvedPlan::workflow() const
{
    return workflow_name;
}

const EngineResource &ResolvedPlan::engine() const
{
    return engine_resource;
}

HostTarget ResolvedPlan::host() const
{
    return build_host;
}

const std::vector<ResolvedStep> &ResolvedPlan::steps() const
{
    return resolved_steps;
}

const EnvironmentPlan &ResolvedPlan::environment() const
{
    return environment_plan;
}

Result<std::string_view> host_target_name(HostTarget target)
{
    switch (target)
    {
    case HostTarget::Windows:
        return Result<std::string_view>::success("windows");
    case HostTarget::Linux:
        return Result<std::string_view>::success("linux");
    case HostTarget::MacOS:
        return Result<std::string_view>::success("macos");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidState, "Unknown host target"});
}

} // namespace dh
