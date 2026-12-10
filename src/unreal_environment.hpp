#pragma once

#include "workflow.hpp"
#include <filesystem>

namespace dh
{
enum class UnrealDistribution
{
    Unknown,
    EpicLauncher,
    Source,
};

enum class UnrealEnvironmentPlatform
{
    Unknown,
    Win64,
    WindowsArm64,
    Linux,
    MacOS,
};

struct UnrealBuildIdentity
{
    UnrealDistribution distribution{UnrealDistribution::Unknown};
    environment::Version version;
    std::uint32_t changelist{};
    std::string_view build_id;
    std::optional<std::uint32_t> preview{};
    bool operator==(const UnrealBuildIdentity &) const = default;
};

namespace unreal_requirements
{
inline constexpr auto msvc = "msvc";
inline constexpr auto windows_sdk = "windows_sdk";
inline constexpr auto unreal_editor = "unreal_editor";
inline constexpr auto unreal_automation_tool = "unreal_automation_tool";
inline constexpr auto unreal_dotnet = "unreal_dotnet";
inline constexpr auto unreal_pak = "unreal_pak";
} // namespace unreal_requirements

enum class QualifiedUnrealBuild
{
    ue53,
    ue54,
    ue55,
    ue56,
    ue57,
    ue58,
    ue59_preview2
};

UnrealBuildIdentity qualified_unreal_identity(QualifiedUnrealBuild build);
UnrealEnvironmentPlatform current_unreal_environment_platform();
UnrealBuildIdentity identify_unreal_environment(const std::filesystem::path &root);

// The caller first validates the selected recipe and its parent chain.
bool uses_engine_environment(std::span<const environment::Recipe> catalog, std::string_view selected);

enum class UnrealDotnetScope
{
    Host,
    Sdk,
};

environment::Observation observe_unreal_requirement(const std::filesystem::path &root,
                                                    const environment::RequirementId &id,
                                                    const environment::VersionConstraint &required,
                                                    UnrealDotnetScope dotnet_scope = UnrealDotnetScope::Sdk);

struct UnrealEnvironmentResolution
{
    unsigned recipe_version;
    environment::Resolution requirements;
    UnrealDotnetScope dotnet_scope;
};

// Resolves engine.default or a custom recipe for the selected capabilities. The caller supplies the
// installation identity, host and target. Unsupported identities and platforms throw std::invalid_argument.
UnrealEnvironmentResolution resolve_unreal_environment(
    const UnrealBuildIdentity &build, UnrealEnvironmentPlatform host, UnrealEnvironmentPlatform target,
    std::span<const Capability> capabilities, std::span<const environment::Recipe> custom = {},
    std::string_view selected = engine_default_environment);

UnrealEnvironmentResolution resolve_unreal_environment(const std::filesystem::path &root,
                                                       const WorkflowEnvironment &workflow,
                                                       std::span<const environment::Recipe> custom);
} // namespace dh
