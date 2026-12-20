#pragma once

#include "darkhephy/ugs/distribution.hpp"
#include <darkhephy/models/json_fields.hpp>

namespace dh::ugs
{
namespace fs = std::filesystem;

namespace detail
{
void write_text(const fs::path &path, std::string_view data);
std::uint64_t receipt_number(const json::Fields &fields, std::string_view key);
std::string_view required_string(const json::Fields &fields, std::string_view key);
std::string pinned_receipt(const fs::path &root, const fs::path &output, const fs::path &receipt,
                           std::string_view pin);
} // namespace detail
} // namespace dh::ugs
