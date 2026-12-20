#pragma once

#include "darkhephy/unreal/unreal_targets.hpp"
#include <darkhephy/models/json_fields.hpp>
#include <optional>
#include <set>
#include <string_view>

namespace dh::unreal_target_metadata
{
struct TargetRules
{
    std::optional<build::BuildRole> role;
    std::set<build::BuildConfiguration> configurations;
    std::set<build::TargetPlatform> platforms;
    bool requires_unique_environment = false;
    std::optional<std::string> launch_module{};
};

enum class ProjectType
{
    Any,
    Code,
    Content,
};

struct InstalledVariant
{
    build::BuildRole role;
    build::BuildConfiguration configuration;
    ProjectType project;
    std::string architecture;
    std::string required_file;
};

std::string read(const std::filesystem::path &path);
std::optional<build::BuildRole> role(std::string_view name);
std::optional<build::BuildConfiguration> configuration(std::string_view name);
std::optional<TargetRules> target_rules(std::string_view text, std::string_view target);
std::vector<InstalledVariant> installed_variants(std::string_view ini, std::string_view platform);
bool has_installed_override(std::string_view ini);

using json::Fields;
using json::json_fields;
using json::json_objects;
std::optional<std::string_view> json_string(const Fields &fields, std::string_view key);
} // namespace dh::unreal_target_metadata
