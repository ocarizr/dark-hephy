#pragma once

#include "darkhephy/unreal/unreal_environment.hpp"
#include <vector>

namespace dh::unreal_discovery
{
enum class VersionResource
{
    File,
    Product,
};

std::optional<environment::Version> binary_version(const std::filesystem::path &path,
                                                   VersionResource resource = VersionResource::File);
std::vector<std::filesystem::path> directories(const std::filesystem::path &root);
std::vector<std::filesystem::path> toolchain_roots();
std::filesystem::path windows_sdk_root();
bool readable_file(const std::filesystem::path &path);
environment::Observation visual_cpp_runtime(const std::filesystem::path &binaries);
environment::Observation netfx_sdk_observation(UnrealSourceProbeScope scope);
} // namespace dh::unreal_discovery
