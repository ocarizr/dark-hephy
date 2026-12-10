#pragma once

#include "unreal.hpp"

namespace dh::unreal_detail
{
std::string utf8(const std::filesystem::path &path);
int launch(const std::filesystem::path &exe, const std::vector<std::string> &args,
           const UnrealProcessContext &context, const std::filesystem::path &log = {},
           unsigned timeout_ms = 0);
#ifdef _WIN32
int package_selected(const std::filesystem::path &engine_root, HostTarget target,
                     const ResolvedPackageOptions &options, const std::filesystem::path &source,
                     const std::filesystem::path &output, std::optional<artifacts::VerifiedProduct> *verified,
                     const UnrealProcessContext &context);
#endif
} // namespace dh::unreal_detail
