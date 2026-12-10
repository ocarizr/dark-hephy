#pragma once

#include "environment.hpp"
#include <filesystem>

namespace dh
{
inline constexpr auto dependency_root_variable = "DARKHEPHY_DEPENDENCY_ROOT";

std::filesystem::path worker_dependency_root();

environment::Observation observe_custom_requirement(const std::filesystem::path &root,
                                                    const environment::RequirementId &id);
} // namespace dh
