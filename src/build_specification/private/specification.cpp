#include <build_specification/legacy/build.hpp>
#include <string>

namespace dh::build
{
namespace
{
constexpr auto default_role = BuildRole::Game;
constexpr auto default_configuration = BuildConfiguration::Development;

Result<TargetPlatform> native_platform(HostTarget host)
{
    switch (host)
    {
    case HostTarget::Windows:
        return Result<TargetPlatform>::success(TargetPlatform::Windows);
    case HostTarget::Linux:
        return Result<TargetPlatform>::success(TargetPlatform::Linux);
    case HostTarget::MacOS:
        return Result<TargetPlatform>::success(TargetPlatform::MacOS);
    }

    return Result<TargetPlatform>::failure({ErrorCode::InvalidInput, "Unknown build host"});
}
} // namespace

bool Identity::matches(const Identity &planned) const
{
    return engine == planned.engine && role == planned.role && configuration == planned.configuration &&
           platform == planned.platform && architecture == planned.architecture &&
           (!planned.target || target == planned.target) &&
           (!planned.engine_build || engine_build == planned.engine_build);
}

Result<Architecture> native_architecture(TargetPlatform platform)
{
    switch (platform)
    {
    case TargetPlatform::Windows:
    case TargetPlatform::Linux:
        return Result<Architecture>::success(Architecture::X64);
    case TargetPlatform::MacOS:
        return Result<Architecture>::success(Architecture::Arm64);
    }

    return Result<Architecture>::failure({ErrorCode::InvalidInput, "Unknown build target platform"});
}

Result<std::string_view> architecture_name(Architecture architecture)
{
    switch (architecture)
    {
    case Architecture::X64:
        return Result<std::string_view>::success("x64");
    case Architecture::Arm64:
        return Result<std::string_view>::success("arm64");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidInput, "Unknown build architecture"});
}

Result<std::string_view> role_name(BuildRole role)
{
    switch (role)
    {
    case BuildRole::Game:
        return Result<std::string_view>::success("game");
    case BuildRole::Editor:
        return Result<std::string_view>::success("editor");
    case BuildRole::Client:
        return Result<std::string_view>::success("client");
    case BuildRole::Server:
        return Result<std::string_view>::success("server");
    case BuildRole::Program:
        return Result<std::string_view>::success("program");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidInput, "Unknown build role"});
}

bool valid_target_name(std::string_view name)
{
    constexpr std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_";
    constexpr std::string_view identifier = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_0123456789";
    return !name.empty() && letters.find(name.front()) != letters.npos &&
           name.find_first_not_of(identifier) == name.npos;
}

Result<std::string_view> configuration_name(BuildConfiguration configuration)
{
    switch (configuration)
    {
    case BuildConfiguration::Debug:
        return Result<std::string_view>::success("debug");
    case BuildConfiguration::DebugGame:
        return Result<std::string_view>::success("debuggame");
    case BuildConfiguration::Development:
        return Result<std::string_view>::success("development");
    case BuildConfiguration::Test:
        return Result<std::string_view>::success("test");
    case BuildConfiguration::Shipping:
        return Result<std::string_view>::success("shipping");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidInput, "Unknown build configuration"});
}

Result<std::string_view> platform_name(TargetPlatform platform)
{
    switch (platform)
    {
    case TargetPlatform::Windows:
        return Result<std::string_view>::success("windows");
    case TargetPlatform::Linux:
        return Result<std::string_view>::success("linux");
    case TargetPlatform::MacOS:
        return Result<std::string_view>::success("macos");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidInput, "Unknown build target platform"});
}

Result<std::string_view> native_platform_name(TargetPlatform platform)
{
    switch (platform)
    {
    case TargetPlatform::Windows:
        return Result<std::string_view>::success("Win64");
    case TargetPlatform::Linux:
        return Result<std::string_view>::success("Linux");
    case TargetPlatform::MacOS:
        return Result<std::string_view>::success("Mac");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidInput, "Unknown build target platform"});
}

Result<std::string_view> configuration_label(BuildConfiguration configuration)
{
    switch (configuration)
    {
    case BuildConfiguration::Debug:
        return Result<std::string_view>::success("Debug");
    case BuildConfiguration::DebugGame:
        return Result<std::string_view>::success("DebugGame");
    case BuildConfiguration::Development:
        return Result<std::string_view>::success("Development");
    case BuildConfiguration::Test:
        return Result<std::string_view>::success("Test");
    case BuildConfiguration::Shipping:
        return Result<std::string_view>::success("Shipping");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidInput, "Unknown build configuration"});
}

Result<std::string> role_label(BuildRole role)
{
    auto spelling = role_name(role);
    if (auto *error = spelling.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto label = std::string(*spelling.value_if());
    label.front() = static_cast<char>(label.front() - 'a' + 'A');
    return Result<std::string>::success(std::move(label));
}

namespace
{
Result<void> validate_platform(TargetPlatform platform, TargetPlatform host)
{
    if (platform == host)
    {
        return Result<void>::success();
    }

    auto target_name = platform_name(platform);
    if (auto *error = target_name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto host_name = platform_name(host);
    if (auto *error = host_name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return Result<void>::failure(
        {ErrorCode::InvalidInput, "Target '" + std::string(*target_name.value_if()) +
                                      "' requires a native host (supplied host is '" +
                                      std::string(*host_name.value_if()) + "')"});
}
} // namespace

Result<BuildSpecification> resolve(BuildOperation operation, const BuildOptions &options, HostTarget host)
{
    if (operation != BuildOperation::Build && operation != BuildOperation::Package)
    {
        return Result<BuildSpecification>::failure({ErrorCode::InvalidInput, "Unknown build operation"});
    }

    const auto role = options.role.value_or(default_role);
    const auto configuration = options.configuration.value_or(default_configuration);
    auto native = native_platform(host);
    if (auto *error = native.error_if())
    {
        return Result<BuildSpecification>::failure(std::move(*error));
    }

    const auto host_platform = *native.value_if();
    const auto platform = options.platform.value_or(host_platform);
    auto role_spelling = role_name(role);
    if (auto *error = role_spelling.error_if())
    {
        return Result<BuildSpecification>::failure(std::move(*error));
    }

    auto configuration_spelling = configuration_name(configuration);
    if (auto *error = configuration_spelling.error_if())
    {
        return Result<BuildSpecification>::failure(std::move(*error));
    }

    auto supported_platform = validate_platform(platform, host_platform);
    if (auto *error = supported_platform.error_if())
    {
        return Result<BuildSpecification>::failure(std::move(*error));
    }

    if (options.target && !valid_target_name(*options.target))
    {
        return Result<BuildSpecification>::failure(
            {ErrorCode::InvalidInput, "Invalid build target name: expected an ASCII identifier"});
    }

    if (operation == BuildOperation::Package && (role == BuildRole::Editor || role == BuildRole::Program))
    {
        return Result<BuildSpecification>::failure(
            {ErrorCode::InvalidInput,
             "The " + std::string(*role_spelling.value_if()) + " role cannot be packaged"});
    }

    if (role == BuildRole::Editor &&
        (configuration == BuildConfiguration::Test || configuration == BuildConfiguration::Shipping))
    {
        return Result<BuildSpecification>::failure(
            {ErrorCode::InvalidInput,
             "The " + std::string(*role_spelling.value_if()) + " role does not support " +
                 std::string(*configuration_spelling.value_if()) + " configuration"});
    }

    return Result<BuildSpecification>::success(
        BuildSpecification{operation, role, configuration, platform, options.target});
}
} // namespace dh::build
