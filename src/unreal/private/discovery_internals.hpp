#pragma once

#include "target_metadata.hpp"
#include <array>
#include <map>
#include <unreal/targets.hpp>

namespace dh::unreal_discovery
{
using namespace std::string_view_literals;

inline constexpr std::array configurations{
    build::BuildConfiguration::Debug, build::BuildConfiguration::DebugGame,
    build::BuildConfiguration::Development, build::BuildConfiguration::Test,
    build::BuildConfiguration::Shipping};
inline constexpr std::array stock_targets{
    std::pair{build::BuildRole::Game, "UnrealGame"sv},
    std::pair{build::BuildRole::Editor, "UnrealEditor"sv},
    std::pair{build::BuildRole::Client, "UnrealClient"sv},
    std::pair{build::BuildRole::Server, "UnrealServer"sv},
};

struct NativePlatform
{
    std::string_view name;
    std::string_view architecture;
    std::string_view config_directory;
    std::string_view ubt_registration;
};

Result<NativePlatform> native_platform(HostTarget host);

struct NativeTarget
{
    std::string name;
    std::filesystem::path evidence;
    unreal_target_metadata::TargetRules rules;
};

struct ProjectEvidence
{
    UnrealProjectKind kind = UnrealProjectKind::Unknown;
    std::vector<NativeTarget> native_targets;
    std::vector<std::string> unresolved_rules;
    std::vector<std::string> module_rules;
    std::string blocker;
};

std::string lower_ascii(std::string text);
UnrealProjectKind project_descriptor_kind(const std::filesystem::path &project);
ProjectEvidence inspect_project(const std::filesystem::path &project);
UnrealEngineLifecycle inspect_engine_lifecycle(const std::filesystem::path &root, HostTarget host,
                                               const NativePlatform &platform,
                                               const source_control::EngineImport *verified_import,
                                               source_control::InspectEngine inspect_source);
Result<std::vector<unreal_target_metadata::InstalledVariant>> observe_installed_variants(
    const std::filesystem::path &root, const NativePlatform &platform);
std::string diagnostic_path(const std::filesystem::path &path);
using StockTargets = std::map<std::pair<build::BuildRole, build::BuildConfiguration>, UnrealDiscoveredTarget>;
Result<std::filesystem::path> relative_evidence_path(std::string_view value);
StockTargets inspect_stock(const std::filesystem::path &root, const NativePlatform &platform,
                           std::string_view changelist);
} // namespace dh::unreal_discovery
