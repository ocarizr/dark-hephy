#pragma once
#include "environment.hpp"
#include <filesystem>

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
};

using Payload = std::variant<StagedDirectory, ManagedArchive, UnattendedInstaller>;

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

struct Unavailable
{
    Failure failure;
    std::string reason;
};

using Preview = std::variant<Action, Unavailable>;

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
