#pragma once

#include <darkhephy/models/host_target.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace dh::build
{
enum class BuildRole
{
    Game,
    Editor,
    Client,
    Server,
    Program,
};

enum class BuildConfiguration
{
    Debug,
    DebugGame,
    Development,
    Test,
    Shipping,
};

enum class TargetPlatform
{
    Windows,
    Linux,
    MacOS,
};

enum class Architecture
{
    X64,
    Arm64,
};

enum class BuildOperation
{
    Build,
    Package,
};

struct BuildOptions
{
    std::optional<BuildRole> role{};
    std::optional<BuildConfiguration> configuration{};
    std::optional<TargetPlatform> platform{};
    std::optional<std::string> target{};
};

struct BuildSpecification
{
    BuildOperation operation;
    BuildRole role;
    BuildConfiguration configuration;
    TargetPlatform platform;
    std::optional<std::string> target{};
    bool operator==(const BuildSpecification &) const = default;
};

struct Identity
{
    std::string engine;
    BuildRole role;
    BuildConfiguration configuration;
    TargetPlatform platform;
    Architecture architecture;
    std::optional<std::string> target{};
    std::optional<std::string> engine_build{};

    bool operator==(const Identity &) const = default;
    bool matches(const Identity &planned) const;
};

Architecture native_architecture(TargetPlatform platform);
std::string_view architecture_name(Architecture architecture);
std::string_view role_name(BuildRole role);
bool valid_target_name(std::string_view name);
std::string_view configuration_name(BuildConfiguration configuration);
std::string_view platform_name(TargetPlatform platform);
std::string_view native_platform_name(TargetPlatform platform);
std::string_view configuration_label(BuildConfiguration configuration);
std::string role_label(BuildRole role);

// Applies portable rules to a caller-supplied host. Throws std::invalid_argument for an invalid
// request. Project and toolchain availability are adapter decisions.
BuildSpecification resolve(BuildOperation operation, const BuildOptions &options, HostTarget host);
} // namespace dh::build
