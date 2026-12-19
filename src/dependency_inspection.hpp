#pragma once

#include "environment.hpp"
#include <darkhephy/platform_contracts/effects.hpp>
#include <filesystem>

namespace dh
{
inline constexpr auto dependency_root_variable = "DARKHEPHY_DEPENDENCY_ROOT";
#ifdef _WIN32
inline constexpr auto custom_tool_executable = "bin/tool.exe";
#else
inline constexpr auto custom_tool_executable = "bin/tool";
#endif

#ifdef _WIN32
using platform::windows_executable;
using platform::WindowsExecutable;
#endif

std::filesystem::path worker_dependency_root();

std::filesystem::path dependency_installation(const std::filesystem::path &root,
                                              const environment::RequirementId &id);

environment::Observation observe_custom_installation(const std::filesystem::path &installation,
                                                     environment::RequirementKind kind);

environment::Observation observe_custom_requirement(const std::filesystem::path &root,
                                                    const environment::RequirementId &id);
} // namespace dh
