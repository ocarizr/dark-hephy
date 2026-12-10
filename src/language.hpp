#pragma once
#include "model.hpp"
#include <set>
#include <string_view>

namespace dh
{
inline constexpr std::string_view definition_format_version = "1";

struct StagedDependencyGrant
{
    environment::Version version;
    std::string source_root;
};

struct HostProfile
{
    std::set<std::string, std::less<>> effects;
    std::map<std::string, std::string, std::less<>> allowed_roots;
    std::map<environment::RequirementId, StagedDependencyGrant> preparation;
};

HostProfile parse_host_profile(std::string_view text);
Definition parse(std::string_view text);
} // namespace dh
