#pragma once

#include "darkhephy/workflow/workflow.hpp"
#include <darkhephy/source_evidence/git_revision.hpp>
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
    source_control::GitRevisionView source_revision{};
    bool operator==(const UnrealBuildIdentity &) const = default;
};

namespace unreal_requirements
{
inline constexpr auto msvc = "msvc";
inline constexpr auto windows_sdk = "windows_sdk";
inline constexpr auto netfx_sdk = "netfx_sdk";
inline constexpr auto unreal_editor = "unreal_editor";
inline constexpr auto unreal_automation_tool = "unreal_automation_tool";
inline constexpr auto unreal_dotnet = "unreal_dotnet";
inline constexpr auto unreal_pak = "unreal_pak";
inline constexpr auto unreal_build_tool = "unreal_build_tool";
inline constexpr auto unreal_source_dependencies = "unreal_source_dependencies";
inline constexpr auto unreal_win64_platform = "unreal_win64_platform";
inline constexpr auto unreal_dotnet_runtime = "unreal_dotnet_runtime";
inline constexpr auto unreal_dotnet_desktop = "unreal_dotnet_desktop";
inline constexpr auto unreal_vc_runtime = "unreal_vc_runtime";
inline constexpr auto unreal_automation_scripts = "unreal_automation_scripts";
inline constexpr auto unreal_shader_compile_worker = "unreal_shader_compile_worker";
inline constexpr auto unreal_bootstrap_packaged_game = "unreal_bootstrap_packaged_game";
} // namespace unreal_requirements

enum class QualifiedUnrealBuild
{
    ue53,
    ue54,
    ue55,
    ue56,
    ue57,
    ue58,
    ue59,
    ue59_source,
};

UnrealBuildIdentity qualified_unreal_identity(QualifiedUnrealBuild build);
UnrealEnvironmentPlatform current_unreal_environment_platform();
UnrealBuildIdentity identify_unreal_environment(const std::filesystem::path &root);

struct UnrealEngineLifecycle;

bool matches_unreal_source_recipe(const UnrealEngineLifecycle &engine);
std::optional<environment::MachineComponent> unreal_source_machine_component(
    const environment::RequirementId &id);

// Checks ancestry without resolving requirement constraints.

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
    UnrealDistribution distribution;
};

// Resolves engine.default or a custom recipe for the selected capabilities. The caller supplies the
// installation identity, host and target. Unsupported identities and platforms throw std::invalid_argument.
UnrealEnvironmentResolution resolve_unreal_environment(
    const UnrealBuildIdentity &build, UnrealEnvironmentPlatform host, UnrealEnvironmentPlatform target,
    std::span<const Capability> capabilities, std::span<const environment::Recipe> custom = {},
    std::string_view selected = environment::engine_default_recipe, bool builds_source_editor = false);

UnrealEnvironmentResolution resolve_unreal_environment(const std::filesystem::path &root,
                                                       const WorkflowEnvironment &workflow,
                                                       std::span<const environment::Recipe> custom,
                                                       const UnrealEngineLifecycle *lifecycle = nullptr,
                                                       bool builds_checkout_editor = false);

UnrealEnvironmentResolution resolve_unreal_environment(const std::filesystem::path &root,
                                                       const WorkflowEnvironment &workflow,
                                                       std::span<const environment::Recipe> catalog,
                                                       const UnrealEngineLifecycle *source,
                                                       std::span<const EngineSetupAction> checkout_actions);

enum class UnrealSourceProbeScope
{
    Worker,
    MachineHandoff,
};

environment::Observation observe_unreal_source_requirement(
    const UnrealEngineLifecycle &engine, const environment::RequirementId &id,
    const environment::VersionConstraint &required,
    UnrealSourceProbeScope scope = UnrealSourceProbeScope::Worker);
} // namespace dh
