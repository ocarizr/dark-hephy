#pragma once
#include "model.hpp"
#include <set>
#include <string_view>

namespace dh
{
inline constexpr std::string_view definition_format_version = "1";

struct PublicationProfile
{
    std::set<std::string, std::less<>> effects;
    std::map<std::string, std::string, std::less<>> allowed_roots;
};

PublicationProfile parse_publication_profile(std::string_view text);
Definition parse(std::string_view text);
} // namespace dh
