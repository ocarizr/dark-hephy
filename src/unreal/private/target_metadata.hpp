#pragma once

#include <models/json_fields.hpp>
#include <optional>
#include <set>
#include <string_view>
#include <unreal/targets.hpp>
#include <vector>

namespace dh::unreal_target_metadata
{
inline std::string_view trim(std::string_view text)
{
    constexpr std::string_view whitespace = " \t\r\n";
    const auto begin = text.find_first_not_of(whitespace);
    if (begin == text.npos)
    {
        return {};
    }

    return text.substr(begin, text.find_last_not_of(whitespace) - begin + 1);
}

inline std::string_view unquoted(std::string_view text)
{
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"')
    {
        return text.substr(1, text.size() - 2);
    }

    return text;
}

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

std::optional<build::BuildRole> role(std::string_view name);
std::optional<build::BuildConfiguration> configuration(std::string_view name);
Result<TargetRules> target_rules(std::string_view text, std::string_view target);
Result<std::vector<InstalledVariant>> installed_variants(std::string_view ini, std::string_view platform);
bool has_installed_override(std::string_view ini);

using json::Fields;
using json::json_fields;
using json::json_objects;
std::optional<std::string_view> json_string(const Fields &fields, std::string_view key);
} // namespace dh::unreal_target_metadata
