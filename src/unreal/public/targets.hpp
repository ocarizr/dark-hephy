#pragma once

#include <build_specification/legacy/build.hpp>
#include <environment/requirements_and_recipes.hpp>
#include <filesystem>
#include <optional>
#include <source_evidence/query.hpp>
#include <string>
#include <vector>

namespace dh
{
inline constexpr auto unreal_project_extension = ".uproject";

Result<std::filesystem::path> discover_unreal_project(const std::filesystem::path &base);

enum class UnrealBuildDistribution
{
    Unknown,
    Installed,
    SourceBuilt,
};

enum class UnrealEngineState
{
    Unknown,
    Checkout,
    PartiallyPrepared,
    EditorAvailable,
};

struct UnrealEngineLifecycle
{
    std::filesystem::path root;
    UnrealBuildDistribution distribution = UnrealBuildDistribution::Unknown;
    UnrealEngineState state = UnrealEngineState::Unknown;
    std::optional<unsigned> changelist;
    std::optional<environment::Version> source_version;
    std::optional<environment::Version> version{};
    std::optional<std::string> source_revision;
    std::optional<source_control::EngineImport> perforce_import{};
    std::optional<std::string> editor_build_id;
    std::filesystem::path project_files;
    std::filesystem::path editor;
    std::filesystem::path editor_command;
    std::filesystem::path build_tool;
    std::filesystem::path automation_tool;
    std::vector<std::filesystem::path> dotnet_hosts;
    std::string metadata_blocker;
    std::string source_blocker{};
    std::string compile_blocker;
    std::string launch_blocker;
    std::string package_blocker;
    source_control::InspectEngine inspect_source{};
};

UnrealEngineLifecycle inspect_unreal_engine(const std::filesystem::path &root, HostTarget host,
                                            source_control::InspectEngine inspect_source = nullptr);

using UnrealProjectSource = source_control::ProjectSource;

Result<std::string_view> unreal_distribution_name(UnrealBuildDistribution distribution);
Result<std::string_view> unreal_engine_state_name(UnrealEngineState state);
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

    UnrealEngineLifecycle engine;

    UnrealTargetCapability qualify(const build::BuildSpecification &request) const;
};

// Reads project and engine metadata. Eligibility describes evidence for the exact variant;
// compilation, SDK and cook/stage verification are separate.
UnrealTargetDiscovery discover_unreal_targets(const std::filesystem::path &engine_root,
                                              const std::filesystem::path &project, HostTarget host,
                                              bool source_setup = false,
                                              const source_control::EngineImport *verified_import = nullptr,
                                              source_control::InspectEngine inspect_source = nullptr);
} // namespace dh
