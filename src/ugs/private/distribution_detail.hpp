#pragma once

#include <models/json_fields.hpp>
#include <ugs/distribution.hpp>

namespace dh::ugs
{
namespace fs = std::filesystem;

namespace detail
{
Result<artifacts::Manifest> application_manifest(const fs::path &published, const fs::path &destination,
                                                 std::string name,
                                                 const source_control::UgsApplicationSource &source,
                                                 const std::string &version, const Checkpoint &checkpoint);
Result<void> write_text(const fs::path &path, std::string_view data);
Result<std::string_view> receipt_field(const json::Fields &fields, std::string_view key);
Result<json::Fields> receipt_object(const json::Fields &fields, std::string_view key);
Result<std::uint64_t> receipt_number(const json::Fields &fields, std::string_view key);
Result<std::string_view> required_string(const json::Fields &fields, std::string_view key);
Result<std::string> pinned_receipt(const fs::path &root, const fs::path &output, const fs::path &receipt,
                                   std::string_view pin);
} // namespace detail
} // namespace dh::ugs
