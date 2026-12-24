#pragma once

#include <content_policy/evaluation.hpp>
#include <engine_contracts/binding.hpp>
#include <istream>
#include <map>
#include <set>
#include <span>

namespace dh
{
using PackageGraph = std::map<std::string, std::vector<std::string>, std::less<>>;
using PackageReasons = std::map<std::string, std::string, std::less<>>;

struct ExpectedPackage
{
    std::string reason;
    bool required;
};

using ExpectedPackages = std::map<std::string, ExpectedPackage, std::less<>>;

struct PackageComparison
{
    std::set<std::string> missing, unexpected;
    bool verified(const std::set<std::string> &explained_unexpected = {}) const;
};

struct PakPackage
{
    std::string entry;
    bool map;
};

Result<std::string> package_id(std::string_view name);
bool is_unlisted_map(std::string_view id, const PakPackage &package, const PackageReasons &selected);
std::vector<content::Finding> unreal_content_findings(const content::Policy &policy, std::string_view id,
                                                      bool unlisted_map = false);
Result<void> require_unreal_game_map(std::string_view asset_id);
Result<ExpectedPackages> expected_packages(const PackageGraph &graph, const PackageReasons &selected,
                                           const PackageReasons &startup);
Result<PackageReasons> selected_package_roots(const ResolvedPackageOptions &options);
Result<PackageGraph> source_package_graph(std::istream &pages);
Result<ExpectedPackages> cook_list_packages(std::string_view log, const PackageReasons &selected);
PackageComparison compare_packages(const ExpectedPackages &expected, const std::set<std::string> &observed);
enum class PakListingFormat
{
    QuotedMount,
    LegacyMount,
};

Result<std::map<std::string, PakPackage>> parse_pak_listing(
    std::string_view log, std::string_view project, PakListingFormat format = PakListingFormat::QuotedMount);
inline constexpr std::string_view io_store_listing_header =
    "OrderInContainer, ChunkId, PackageId, PackageName, Filename, ContainerName, Offset, OffsetOnDisk, "
    "Size, CompressedSize, Hash, ChunkType, ClassType, PakChunk, Platform, InstallType, DeliveryType, "
    "PartitionIndex, OffsetInPartition";
Result<std::map<std::string, PakPackage>> parse_io_store_listing(std::string_view csv,
                                                                 std::string_view project,
                                                                 std::string_view container,
                                                                 std::uint32_t chunk_count,
                                                                 std::span<const std::uint64_t> partitions);
Result<bool> package_booted(std::string_view log, std::string_view package);
} // namespace dh
