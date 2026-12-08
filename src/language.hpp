#pragma once
#include "model.hpp"
#include <string_view>

namespace dh
{
inline constexpr std::string_view definition_format_version = "1";

Definition parse(std::string_view text);
} // namespace dh
