#pragma once

#include "workflow.hpp"
#include <istream>
#include <set>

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
    bool verified() const;
};

struct PakPackage
{
    std::string entry;
    bool map;
};

std::string package_id(std::string_view name);
ExpectedPackages expected_packages(const PackageGraph &graph, const PackageReasons &selected,
                                   const PackageReasons &startup);
PackageReasons selected_package_roots(const ResolvedPackageOptions &options);
PackageGraph source_package_graph(std::istream &pages);
ExpectedPackages cook_list_packages(std::string_view log, const PackageReasons &selected);
PackageComparison compare_packages(const ExpectedPackages &expected, const std::set<std::string> &observed);
enum class PakListingFormat
{
    QuotedMount,
    LegacyMount,
};

std::map<std::string, PakPackage> parse_pak_listing(std::string_view log, std::string_view project,
                                                    PakListingFormat format = PakListingFormat::QuotedMount);
bool package_booted(std::string_view log, std::string_view package);
} // namespace dh
