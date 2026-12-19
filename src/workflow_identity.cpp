#include "workflow_detail.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

namespace dh
{
build::Identity ResolvedBuild::identity(std::string_view engine) const
{
    return {std::string(engine),
            specification.role,
            specification.configuration,
            specification.platform,
            build::native_architecture(specification.platform),
            target};
}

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

std::string_view host_target_name(HostTarget target)
{
    switch (target)
    {
    case HostTarget::Windows:
        return "windows";
    case HostTarget::Linux:
        return "linux";
    case HostTarget::MacOS:
        return "macos";
    }

    throw std::logic_error("Unknown host target");
}

} // namespace dh
