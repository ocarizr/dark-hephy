#pragma once

#include "build.hpp"
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace dh
{
enum class UnrealBuildDistribution
{
    Unknown,
    Installed,
    SourceBuilt,
};

enum class UnrealProjectKind
{
    Unknown,
    Native,
    ContentOnly,
};

enum class UnrealTargetEligibility
{
    Unknown,
    Unsupported,
    Ambiguous,
    Eligible,
};

struct UnrealDiscoveredTarget
{
    std::string name;
    build::BuildRole role;
    std::filesystem::path evidence;
};

struct UnrealTargetCapability
{
    build::BuildSpecification specification;
    UnrealTargetEligibility eligibility = UnrealTargetEligibility::Unknown;
    std::optional<UnrealDiscoveredTarget> target;
    std::string diagnostic;
};

struct UnrealTargetDiscovery
{
    HostTarget host;
    UnrealBuildDistribution distribution = UnrealBuildDistribution::Unknown;
    UnrealProjectKind project_kind = UnrealProjectKind::Unknown;
    std::vector<UnrealDiscoveredTarget> targets;
    std::vector<UnrealTargetCapability> capabilities;

    UnrealTargetCapability qualify(const build::BuildSpecification &request) const;
};

// Reads project and engine metadata. Eligibility describes evidence for the exact variant;
// compilation, SDK and cook/stage verification are separate.
UnrealTargetDiscovery discover_unreal_targets(const std::filesystem::path &engine_root,
                                              const std::filesystem::path &project, HostTarget host);
} // namespace dh
