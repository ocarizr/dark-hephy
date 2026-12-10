#pragma once

#include "host_target.hpp"
#include <optional>
#include <string_view>

namespace dh::build
{
enum class BuildRole
{
    Game,
    Editor,
    Client,
    Server,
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
};

struct BuildSpecification
{
    BuildOperation operation;
    BuildRole role;
    BuildConfiguration configuration;
    TargetPlatform platform;
    bool operator==(const BuildSpecification &) const = default;
};

std::string_view role_name(BuildRole role);
std::string_view configuration_name(BuildConfiguration configuration);
std::string_view platform_name(TargetPlatform platform);

// Applies portable rules to a caller-supplied host. Throws std::invalid_argument for an invalid
// request. Project and toolchain availability are adapter decisions.
BuildSpecification resolve(BuildOperation operation, const BuildOptions &options, HostTarget host);
} // namespace dh::build
