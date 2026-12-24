#include "adapter_internals.hpp"
#include <filesystem>
#include <models/legacy/host_target.hpp>
#include <stdexcept>
#include <unreal/environment.hpp>

namespace dh
{
EngineAdapter unreal_package_adapter(const std::filesystem::path &, HostTarget, source_control::InspectEngine)
{
    return unreal_adapter;
}

Result<engine::CompletedOperation> unreal_detail::package_selected(
    const UnrealTools &, HostTarget, const ResolvedBuild &, const ResolvedPackageOptions &,
    const std::filesystem::path &, const std::filesystem::path &, std::optional<artifacts::VerifiedProduct> *,
    const UnrealProcessContext &)
{
    return Result<engine::CompletedOperation>::failure(
        {ErrorCode::InvalidInput, "Unreal selected packaging requires a qualified installation and mode"});
}

Result<void> validate_unreal_package_output(const std::filesystem::path &, const std::filesystem::path &)
{
    return Result<void>::success();
}

UnrealEnvironmentPlatform current_unreal_environment_platform()
{
    return current_host_target() == HostTarget::MacOS ? UnrealEnvironmentPlatform::MacOS
                                                      : UnrealEnvironmentPlatform::Linux;
}

Result<UnrealBuildIdentity> identify_unreal_environment(const std::filesystem::path &)
{
    return Result<UnrealBuildIdentity>::failure(
        {ErrorCode::Unavailable, "Unreal engine.default requires a Windows x64 host and Win64 target"});
}

environment::Observation observe_unreal_requirement(const std::filesystem::path &,
                                                    const environment::RequirementId &,
                                                    const environment::VersionConstraint &, UnrealDotnetScope)
{
    return {environment::ObservationState::undetectable, {}, "Use a Windows x64 host"};
}

environment::Observation observe_unreal_source_requirement(const UnrealEngineLifecycle &,
                                                           const environment::RequirementId &,
                                                           const environment::VersionConstraint &,
                                                           UnrealSourceProbeScope)
{
    return {environment::ObservationState::undetectable, {}, "Use a Windows x64 host"};
}
} // namespace dh
