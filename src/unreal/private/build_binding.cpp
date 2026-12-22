#include "adapter_internals.hpp"

namespace dh
{
namespace fs = std::filesystem;
using unreal_detail::check_package_variant;

QualifyBuildTarget unreal_build_target_resolver(fs::path root, fs::path project, HostTarget host,
                                                bool source_setup,
                                                std::optional<UnrealEngineLifecycle> *inspected_engine,
                                                std::optional<source_control::EngineImport> verified_import,
                                                source_control::InspectEngine inspect_source)
{
    return [root = std::move(root), project = std::move(project), host, source_setup, inspected_engine,
            verified_import = std::move(verified_import), inspect_source,
            discovery = std::optional<UnrealTargetDiscovery>{}](
               const build::BuildSpecification &spec, const ResolvedPackageOptions &package) mutable {
        if (spec.operation == build::BuildOperation::Package)
        {
            check_package_variant(spec, package);
        }

        if (!discovery)
        {
            discovery =
                discover_unreal_targets(root, project, host, source_setup,
                                        verified_import ? &*verified_import : nullptr, inspect_source);
            if (inspected_engine)
            {
                *inspected_engine = discovery->engine;
            }
        }

        const auto decision = discovery->qualify(spec);
        if (decision.eligibility == UnrealTargetEligibility::Eligible)
        {
            return decision.target.value().name;
        }

        std::string_view status = "unknown";
        if (decision.eligibility == UnrealTargetEligibility::Unsupported)
        {
            status = "unsupported";
        }
        else if (decision.eligibility == UnrealTargetEligibility::Ambiguous)
        {
            status = "ambiguous";
        }

        auto message = "Unreal target " + std::string(status) + ": " + decision.diagnostic;
        const auto &engine = discovery->engine;
        if (!source_setup && supports_unreal_source_setup(host) &&
            engine.distribution == UnrealBuildDistribution::SourceBuilt &&
            decision.eligibility == UnrealTargetEligibility::Unknown &&
            (!engine.compile_blocker.empty() || !engine.package_blocker.empty()))
        {
            message += ". A pipeline beginning with setup can prepare source tools";
        }

        throw std::invalid_argument(message);
    };
}
} // namespace dh
