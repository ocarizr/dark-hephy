#pragma once
#include <environment/requirements_and_recipes.hpp>
#include <filesystem>
#include <result/result.hpp>

namespace dh::provisioning
{
struct StagedDirectory
{
    std::filesystem::path source_root;
};

struct ManagedArchive
{
    std::filesystem::path file;
    std::string sha256;
};

struct UnattendedInstaller
{
    std::filesystem::path file;
    std::string sha256;
    bool operator==(const UnattendedInstaller &) const = default;
};

using Payload = std::variant<StagedDirectory, ManagedArchive, UnattendedInstaller>;

using environment::MachineComponent;

enum class MachinePlatform
{
    Win64,
    WinArm64
};

inline constexpr MachineComponent machine_components[]{MachineComponent::Msvc, MachineComponent::WindowsSdk,
                                                       MachineComponent::VcRuntime,
                                                       MachineComponent::NetFxSdk};
inline constexpr MachinePlatform machine_platforms[]{MachinePlatform::Win64, MachinePlatform::WinArm64};
inline constexpr unsigned managed_install_revision = 1;
inline constexpr environment::Version netfx_developer_pack_version{4, 8};
inline constexpr std::string_view netfx_developer_pack_sha256 =
    "b37882cda5610b291b2a984e4c2270f67a448f79d6b1f78337736c95b35c5a7f";
inline constexpr std::string_view netfx_developer_pack_arguments[]{"/install", "/quiet", "/norestart"};

constexpr std::string_view component_name(MachineComponent component)
{
    switch (component)
    {
    case MachineComponent::Msvc:
        return "msvc";
    case MachineComponent::WindowsSdk:
        return "windows_sdk";
    case MachineComponent::VcRuntime:
        return "unreal_vc_runtime";
    case MachineComponent::NetFxSdk:
        return "netfx_sdk";
    }

    return {};
}

constexpr std::string_view platform_name(MachinePlatform platform)
{
    return platform == MachinePlatform::Win64 ? "Win64" : "WinArm64";
}

struct MachineInstallScope
{
    unsigned revision;
    MachinePlatform platform;
    MachineComponent component;
    bool operator==(const MachineInstallScope &) const = default;
};

struct MachineInstallRecipe
{
    MachineInstallScope scope;
    environment::Version version;
    UnattendedInstaller payload;
    std::vector<std::string> arguments;
    std::string layout_sha256 = {};
    bool operator==(const MachineInstallRecipe &) const = default;

    bool shares_installer_with(const MachineInstallRecipe &other) const
    {
        return layout_sha256 == other.layout_sha256 && payload == other.payload &&
               arguments == other.arguments;
    }
};

struct MachineInstallPolicy
{
    std::map<std::string, MachineInstallRecipe> recipes;
    std::map<std::string, MachineInstallScope> grants;
};

struct MachineInstallAction
{
    std::string recipe;
    MachineInstallRecipe install;
    static constexpr auto permission = "administrator";
    static constexpr bool restart_possible = true;
    environment::VersionConstraint required;
    bool operator==(const MachineInstallAction &) const = default;
};

struct Grant
{
    environment::Version version;
    Payload payload;
};

using Grants = std::map<environment::RequirementId, Grant>;

enum class Provider
{
    StagedDirectory,
    ManagedArchive,
    UnattendedInstaller
};

struct Action
{
    environment::RequirementId id;
    environment::Version version;
    std::filesystem::path source;
    std::filesystem::path destination;
    Provider provider;
    std::string identity;
    bool operator==(const Action &) const = default;
};

enum class Failure
{
    Denied,
    Unavailable,
    Conflict,
    Integrity,
    Cancelled
};

constexpr ErrorCode error_code(Failure failure)
{
    switch (failure)
    {
    case Failure::Denied:
        return ErrorCode::InvalidInput;
    case Failure::Conflict:
        return ErrorCode::InvalidState;
    case Failure::Integrity:
        return ErrorCode::DependencyFailure;
    case Failure::Cancelled:
        return ErrorCode::Cancelled;
    case Failure::Unavailable:
        return ErrorCode::Unavailable;
    }

    return ErrorCode::Unavailable;
}

constexpr Failure preparation_failure(ErrorCode code)
{
    switch (code)
    {
    case ErrorCode::InvalidInput:
        return Failure::Denied;
    case ErrorCode::InvalidState:
        return Failure::Conflict;
    case ErrorCode::DependencyFailure:
        return Failure::Integrity;
    case ErrorCode::Cancelled:
        return Failure::Cancelled;
    default:
        return Failure::Unavailable;
    }
}

struct Unavailable
{
    Failure failure;
    std::string reason;
};

using Preview = std::variant<Action, Unavailable>;
using MachineInstallPreview = std::variant<MachineInstallAction, Unavailable>;

constexpr std::string_view action_name(Provider provider)
{
    switch (provider)
    {
    case Provider::StagedDirectory:
        return "activate_staged_dependency";
    case Provider::ManagedArchive:
        return "extract_managed_archive";
    case Provider::UnattendedInstaller:
        return "run_unattended_installer";
    }

    return {};
}

constexpr bool executes_payload(Provider provider)
{
    return provider == Provider::UnattendedInstaller;
}
} // namespace dh::provisioning

namespace dh
{
enum class DependencyDisposition
{
    Reused,
    Preparable,
    Blocked,
    Denied,
    Unknown,
};

struct PlannedDependency
{
    DependencyInspection dependency;
    DependencyDisposition disposition;
    std::string reason;
};
} // namespace dh
