#pragma once

#include <map>
#include <result/result.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dh::source_control::detail
{
using Row = std::map<std::string, std::string, std::less<>>;
using Rows = std::vector<Row>;

Result<Rows> parse_response(std::string_view text, std::span<const std::string_view> keys,
                            bool allow_no_matches);
} // namespace dh::source_control::detail
