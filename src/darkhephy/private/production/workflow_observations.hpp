#pragma once

#include "production/workflow_runtime.hpp"

namespace dh::production
{
struct ObservedEngine
{
    std::optional<UnrealEngineLifecycle> lifecycle;

    const auto *source() const
    {
        return supports_unreal_source_setup(current_host_target()) && lifecycle &&
                       lifecycle->distribution == UnrealBuildDistribution::SourceBuilt
                   ? &*lifecycle
                   : nullptr;
    }

    const auto *report(bool explicit_engine) const
    {
        return lifecycle && (explicit_engine || lifecycle->distribution != UnrealBuildDistribution::Unknown)
                   ? &*lifecycle
                   : nullptr;
    }
};

Result<application::WorkflowPlanning> observe_unreal_workflow(const WorkflowOptions &, const Definition &,
                                                              application::WorkflowUse, ObservedEngine &,
                                                              OperatorProfile &);
} // namespace dh::production
