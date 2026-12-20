#include "darkhephy/unreal/unreal.hpp"
#include <algorithm>

namespace dh
{
UnrealOperationPorts::UnrealOperationPorts(UnrealTools selected_tools) : tools(std::move(selected_tools))
{
}

EngineAdapter UnrealOperationPorts::describe() const
{
    return unreal_adapter;
}

engine::ProbeResult UnrealOperationPorts::probe(const engine::ProbeRequest &request) const
{
    engine::ProbeResult result;
    result.adapter = request.inspect_package_variants
                         ? unreal_package_adapter(request.root, request.host, tools.engine_source)
                         : describe();
    if (request.root.empty())
    {
        return result;
    }

    const auto installed = inspect_unreal_engine(request.root, request.host, tools.engine_source);
    result.identity = {installed.root, installed.version, installed.editor_build_id,
                       installed.source_revision};
    if (!request.project.empty())
    {
        const auto discovery = discover_unreal_targets(request.root, request.project, request.host, false,
                                                       nullptr, tools.engine_source);
        for (const auto &variant : discovery.capabilities)
        {
            using enum UnrealTargetEligibility;
            const auto status = variant.eligibility == Eligible      ? engine::Status::Ready
                                : variant.eligibility == Unsupported ? engine::Status::Unsupported
                                                                     : engine::Status::Blocked;
            result.variants.push_back({variant.specification,
                                       variant.target ? std::optional{variant.target->name} : std::nullopt,
                                       status, variant.diagnostic});
        }
    }

    const auto observe = [&](Capability capability, const std::string &diagnostic) {
        using enum environment::ObservationState;
        result.requirements.push_back({capability, {diagnostic.empty() ? present : missing, {}, diagnostic}});
        if (!diagnostic.empty())
        {
            result.blockers.push_back({capability, diagnostic});
        }
    };
    if (installed.distribution == UnrealBuildDistribution::SourceBuilt)
    {
        observe(Capability::EditorBuild, installed.compile_blocker);
        observe(Capability::Compilation, installed.compile_blocker);
        observe(Capability::AssetValidation, installed.launch_blocker);
        observe(Capability::AutomationTests, installed.launch_blocker);
        observe(Capability::Packaging, installed.package_blocker);
    }

    return result;
}
} // namespace dh
