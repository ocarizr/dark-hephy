#include "distribution_detail.hpp"
#include <artifacts/publication_compatibility.hpp>
#include <fstream>
#include <platform_contracts/bounded_metadata.hpp>
#include <result/throwing_boundary.hpp>

namespace dh::ugs::detail
{
namespace fs = std::filesystem;
constexpr auto missing_string = "Missing string in UGS target or module metadata: ";

void write_text(const fs::path &path, std::string_view data)
{
    std::ofstream file(path, std::ios::binary);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    file << data;
    file.close();
}

std::uint64_t receipt_number(const json::Fields &fields, std::string_view key)
{
    if (!fields.contains(key))
    {
        // Preserve the established native lookup diagnostic at this receipt boundary.
        (void)fields.at(key);
    }

    return dh::legacy::value_or_throw(
        json::unsigned_field(fields, key, "Invalid number in the pinned UGS receipt"));
}

std::string_view required_string(const json::Fields &fields, std::string_view key)
{
    return dh::legacy::metadata_or_throw(json::require_string_field(fields, key, missing_string));
}

std::string pinned_receipt(const fs::path &root, const fs::path &output, const fs::path &receipt,
                           std::string_view pin)
{
    if (!receipt.is_absolute() || fs::canonical(receipt) != receipt ||
        artifacts::contains_physical_path(root, receipt) ||
        artifacts::contains_physical_path(output.parent_path(), receipt))
    {
        throw std::invalid_argument("UGS resume requires a bounded receipt outside the source and run roots");
    }

    const auto text = legacy::metadata_or_throw(platform::read_metadata(receipt));
    if (text.size() != fs::file_size(receipt) || artifacts::sha256(text) != pin)
    {
        throw std::invalid_argument("UGS resume receipt differs from the independent operator SHA-256 pin");
    }

    return text;
}

} // namespace dh::ugs::detail
