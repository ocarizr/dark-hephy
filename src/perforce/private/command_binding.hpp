#pragma once
#include <filesystem>
#include <result/result.hpp>
#include <string>

namespace dh::source_control
{
namespace fs = std::filesystem;

namespace detail
{
inline constexpr auto source_binding = "DARKHEPHY_SOURCE";
inline constexpr auto workspace_setting = "DARKHEPHY_P4_ROOT";
std::string setting(const char *name);
Result<bool> in_workspace(const fs::path &path);
} // namespace detail
} // namespace dh::source_control
