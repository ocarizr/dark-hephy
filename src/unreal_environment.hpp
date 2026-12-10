#pragma once

#include "workflow.hpp"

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

struct UnrealEnvironmentResolution
{
    unsigned recipe_version;
    environment::Resolution requirements;
};

// Resolves engine.default or a custom recipe for the selected capabilities. The caller supplies the
// installation identity, host and target. Unsupported identities and platforms throw std::invalid_argument.
UnrealEnvironmentResolution resolve_unreal_environment(
    const UnrealBuildIdentity &build, UnrealEnvironmentPlatform host, UnrealEnvironmentPlatform target,
    std::span<const Capability> capabilities, std::span<const environment::Recipe> custom = {},
    std::string_view selected = engine_default_environment);
} // namespace dh
