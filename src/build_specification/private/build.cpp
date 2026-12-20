#include "darkhephy/build_specification/legacy/build.hpp"
#include <stdexcept>
#include <string>

namespace dh::build
{
namespace
{
constexpr auto default_role = BuildRole::Game;
constexpr auto default_configuration = BuildConfiguration::Development;

TargetPlatform native_platform(HostTarget host)
{
    switch (host)
    {
    case HostTarget::Windows:
        return TargetPlatform::Windows;
    case HostTarget::Linux:
        return TargetPlatform::Linux;
    case HostTarget::MacOS:
        return TargetPlatform::MacOS;
    }

    throw std::invalid_argument("Unknown build host");
}
} // namespace

bool Identity::matches(const Identity &planned) const
{
    return engine == planned.engine && role == planned.role && configuration == planned.configuration &&
           platform == planned.platform && architecture == planned.architecture &&
           (!planned.target || target == planned.target) &&
           (!planned.engine_build || engine_build == planned.engine_build);
}

Architecture native_architecture(TargetPlatform platform)
{
    switch (platform)
    {
    case TargetPlatform::Windows:
    case TargetPlatform::Linux:
        return Architecture::X64;
    case TargetPlatform::MacOS:
        return Architecture::Arm64;
    }

    throw std::invalid_argument("Unknown build target platform");
}

std::string_view architecture_name(Architecture architecture)
{
    switch (architecture)
    {
    case Architecture::X64:
        return "x64";
    case Architecture::Arm64:
        return "arm64";
    }

    throw std::invalid_argument("Unknown build architecture");
}

std::string_view role_name(BuildRole role)
{
    switch (role)
    {
    case BuildRole::Game:
        return "game";
    case BuildRole::Editor:
        return "editor";
    case BuildRole::Client:
        return "client";
    case BuildRole::Server:
        return "server";
    case BuildRole::Program:
        return "program";
    }

    throw std::invalid_argument("Unknown build role");
}

bool valid_target_name(std::string_view name)
{
    constexpr std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_";
    constexpr std::string_view identifier = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_0123456789";
    return !name.empty() && letters.find(name.front()) != letters.npos &&
           name.find_first_not_of(identifier) == name.npos;
}

std::string_view configuration_name(BuildConfiguration configuration)
{
    switch (configuration)
    {
    case BuildConfiguration::Debug:
        return "debug";
    case BuildConfiguration::DebugGame:
        return "debuggame";
    case BuildConfiguration::Development:
        return "development";
    case BuildConfiguration::Test:
        return "test";
    case BuildConfiguration::Shipping:
        return "shipping";
    }

    throw std::invalid_argument("Unknown build configuration");
}

std::string_view platform_name(TargetPlatform platform)
{
    switch (platform)
    {
    case TargetPlatform::Windows:
        return "windows";
    case TargetPlatform::Linux:
        return "linux";
    case TargetPlatform::MacOS:
        return "macos";
    }

    throw std::invalid_argument("Unknown build target platform");
}

std::string_view native_platform_name(TargetPlatform platform)
{
    switch (platform)
    {
    case TargetPlatform::Windows:
        return "Win64";
    case TargetPlatform::Linux:
        return "Linux";
    case TargetPlatform::MacOS:
        return "Mac";
    }

    throw std::invalid_argument("Unknown build target platform");
}

std::string_view configuration_label(BuildConfiguration configuration)
{
    switch (configuration)
    {
    case BuildConfiguration::Debug:
        return "Debug";
    case BuildConfiguration::DebugGame:
        return "DebugGame";
    case BuildConfiguration::Development:
        return "Development";
    case BuildConfiguration::Test:
        return "Test";
    case BuildConfiguration::Shipping:
        return "Shipping";
    }

    throw std::invalid_argument("Unknown build configuration");
}

std::string role_label(BuildRole role)
{
    auto label = std::string(role_name(role));
    label.front() = static_cast<char>(label.front() - 'a' + 'A');
    return label;
}

BuildSpecification resolve(BuildOperation operation, const BuildOptions &options, HostTarget host)
{
    if (operation != BuildOperation::Build && operation != BuildOperation::Package)
    {
        throw std::invalid_argument("Unknown build operation");
    }

    const auto role = options.role.value_or(default_role);
    const auto configuration = options.configuration.value_or(default_configuration);
    const auto host_platform = native_platform(host);
    const auto platform = options.platform.value_or(host_platform);
    const auto role_label = role_name(role);
    const auto configuration_label = configuration_name(configuration);

    if (platform != host_platform)
    {
        throw std::invalid_argument("Target '" + std::string(platform_name(platform)) +
                                    "' requires a native host (supplied host is '" +
                                    std::string(platform_name(host_platform)) + "')");
    }

    if (options.target && !valid_target_name(*options.target))
    {
        throw std::invalid_argument("Invalid build target name: expected an ASCII identifier");
    }

    if (operation == BuildOperation::Package && (role == BuildRole::Editor || role == BuildRole::Program))
    {
        throw std::invalid_argument("The " + std::string(role_label) + " role cannot be packaged");
    }

    if (role == BuildRole::Editor &&
        (configuration == BuildConfiguration::Test || configuration == BuildConfiguration::Shipping))
    {
        throw std::invalid_argument("The " + std::string(role_label) + " role does not support " +
                                    std::string(configuration_label) + " configuration");
    }

    return {operation, role, configuration, platform, options.target};
}
} // namespace dh::build
