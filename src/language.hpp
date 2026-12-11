#pragma once
#include "model.hpp"
#include "provisioning_types.hpp"
#include <set>
#include <string_view>

namespace dh
{
inline constexpr std::string_view definition_format_version = "1";

struct HostProfile
{
    std::set<std::string, std::less<>> effects;
    std::map<std::string, std::string, std::less<>> allowed_roots;
    provisioning::Grants preparation;
};

HostProfile parse_host_profile(std::string_view text);
Definition parse(std::string_view text, const std::filesystem::path &entry_file = {});
} // namespace dh
