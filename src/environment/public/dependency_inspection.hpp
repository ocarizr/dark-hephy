#pragma once

#include <environment/requirements_and_recipes.hpp>
#include <filesystem>

namespace dh
{
inline constexpr auto dependency_root_variable = "DARKHEPHY_DEPENDENCY_ROOT";

Result<std::filesystem::path> worker_dependency_root();

std::filesystem::path custom_installation_payload(const std::filesystem::path &installation,
                                                  environment::RequirementKind kind);

Result<std::filesystem::path> dependency_installation(const std::filesystem::path &root,
                                                      const environment::RequirementId &id);

Result<environment::Observation> observe_custom_installation(const std::filesystem::path &installation,
                                                             environment::RequirementKind kind);

environment::Observation observe_custom_requirement(const std::filesystem::path &root,
                                                    const environment::RequirementId &id);
} // namespace dh
