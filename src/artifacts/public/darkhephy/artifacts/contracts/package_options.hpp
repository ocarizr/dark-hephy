#pragma once
#include <string_view>

namespace dh
{
enum class PackageArchive
{
    Zip,
};

inline constexpr std::string_view zip_archive_format = "zip";

enum class PackageContainer
{
    Pak,
    IoStore,
    ProjectDefault,
};
} // namespace dh
