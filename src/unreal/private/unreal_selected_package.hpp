#pragma once

#include "unreal_package_product.hpp"
#include "unreal_packaging_discovery.hpp"

namespace dh::unreal_detail
{
using unreal_discovery::SelectedPackageBuild;

inline constexpr auto stage_directory = "stage";
inline constexpr auto windows_game_stage = "Windows";
inline constexpr auto staged_binaries_directory = "Binaries/Win64";
inline constexpr auto stock_game_target = "UnrealGame";
inline constexpr const char *project_inputs[]{"Config",   "Content",   "Source",  "Plugins",
                                              "Build",    "Platforms", "Shaders", "Localization",
                                              "Binaries", "Restricted"};

struct ObservedPackage
{
    dh::PakPackage package;
    std::string archive, listing;
};

struct StageInventory
{
    std::map<std::string, ObservedPackage> packages;
    dh::artifacts::FileInventory files;
    std::optional<dh::PackageContainer> mode;
};

struct ContentReport
{
    dh::artifacts::ContentQualification qualification;
    std::set<std::string> explained;
    size_t blocked;
};

struct StagedGame
{
    fs::path executable;
    std::optional<std::string> project_argument{};
};

void write_evidence(const fs::path &path, std::string_view content);
std::string read_evidence(const fs::path &path);
void invoke(const fs::path &output, std::string name, const fs::path &exe,
            const std::vector<std::string> &args, const dh::UnrealProcessContext &process,
            unsigned timeout_ms = 0);
void create_fresh_directory(const fs::path &directory);
void invoke_uat(const dh::UnrealTools &tools, const fs::path &output, const std::string &name,
                std::vector<std::string> args, const dh::UnrealProcessContext &process);
void require_plain_path(const fs::path &path);
void prepare_package_project(const fs::path &source, const fs::path &project,
                             const dh::ResolvedPackageOptions &options);
std::string list_cook(const dh::UnrealTools &tools, const fs::path &project, const fs::path &output,
                      const std::string &name, const std::string &maps, bool dump_graph,
                      std::string_view cook_instigators, const dh::UnrealProcessContext &process);
dh::PackageGraph read_source_graph(const fs::path &project);
void require_supported_dependencies(const dh::PackageGraph &graph, const dh::ExpectedPackages &expected);
std::string stage_path(const fs::path &path);
void inspect_stage(const dh::UnrealTools &tools, const fs::path &output, const fs::path &stage,
                   std::string_view project, const SelectedPackageBuild &build,
                   dh::PackageContainer requested, StageInventory &inventory,
                   const dh::UnrealProcessContext &process);
StagedGame staged_game(const fs::path &stage, const fs::path &project, const dh::ResolvedBuild &variant);
std::optional<std::string> staged_target(const fs::path &engine, const fs::path &project,
                                         const dh::build::Identity &identity, const StageInventory &inventory,
                                         bool named, const SelectedPackageBuild &build);
ContentReport write_content_report(const fs::path &output, const dh::ResolvedContentPolicy &selection,
                                   const dh::build::Identity &identity, const dh::ExpectedPackages &expected,
                                   const StageInventory &inventory, const dh::PackageReasons &selected,
                                   const dh::PackageComparison &comparison, bool complete);
void write_inventory(const fs::path &output, const SelectedPackageBuild &build,
                     const dh::build::Identity &identity, const fs::path &boot_executable,
                     const dh::ExpectedPackages &expected, const StageInventory &inventory,
                     const dh::PackageComparison &comparison, std::string_view status,
                     std::optional<bool> booted, const std::vector<std::string> &errors,
                     const std::optional<std::string> &name, dh::PackageContainer requested,
                     const std::optional<ContentReport> &policy,
                     const std::optional<dh::source_control::GitWorkspace> &workspace);

void verify_package_boot(const StagedGame &game, const fs::path &output, const UnrealProcessContext &process,
                         unreal_discovery::NullRhiShaderModel shader);
} // namespace dh::unreal_detail
