#include "adapter_internals.hpp"

namespace dh
{
namespace fs = std::filesystem;
using unreal_detail::check_package_variant;

namespace
{
std::string_view target_status(UnrealTargetEligibility eligibility)
{
    switch (eligibility)
    {
    case UnrealTargetEligibility::Unsupported:
        return "unsupported";
    case UnrealTargetEligibility::Ambiguous:
        return "ambiguous";
    default:
        return "unknown";
    }
}
} // namespace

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
            auto valid = check_package_variant(spec, package);
            if (auto *error = valid.error_if())
            {
                return Result<std::string>::failure(std::move(*error));
            }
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
            if (decision.target)
            {
                return Result<std::string>::success(decision.target->name);
            }

            return Result<std::string>::failure(
                {ErrorCode::InvalidState, "Eligible Unreal target has no name"});
        }

        auto message =
            "Unreal target " + std::string(target_status(decision.eligibility)) + ": " + decision.diagnostic;
        const auto &engine = discovery->engine;
        if (!source_setup && supports_unreal_source_setup(host) &&
            engine.distribution == UnrealBuildDistribution::SourceBuilt &&
            decision.eligibility == UnrealTargetEligibility::Unknown &&
            (!engine.compile_blocker.empty() || !engine.package_blocker.empty()))
        {
            message += ". A pipeline beginning with setup can prepare source tools";
        }

        return Result<std::string>::failure({ErrorCode::InvalidInput, std::move(message)});
    };
}
} // namespace dh
