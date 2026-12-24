#pragma once

#include <span>
#include <unreal/environment.hpp>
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
Result<std::vector<std::filesystem::path>> directories(const std::filesystem::path &root);
Result<std::vector<std::filesystem::path>> toolchain_roots();
Result<std::filesystem::path> windows_sdk_root();
Result<bool> readable_file(const std::filesystem::path &path, bool nonempty = false);
Result<bool> readable_files(const std::filesystem::path &directory, std::span<const char *const> files,
                            bool nonempty = false);
environment::Observation visual_cpp_runtime(const std::filesystem::path &binaries);
environment::Observation netfx_sdk_observation(UnrealSourceProbeScope scope);
} // namespace dh::unreal_discovery
