#include "distribution_detail.hpp"
#include <artifacts/publication_compatibility.hpp>
#include <fstream>
#include <limits>
#include <platform_contracts/bounded_metadata.hpp>
#include <platform_contracts/paths.hpp>

namespace dh::ugs
{
Result<std::filesystem::path> ResumeReceipt::path() const
{
    return platform::path_from_utf8(path_utf8);
}

Result<std::optional<ResumeReceipt>> select_resume_receipt(std::optional<std::string> receipt,
                                                           std::optional<std::string> pin)
{
    if (receipt.has_value() != pin.has_value())
    {
        return Result<std::optional<ResumeReceipt>>::failure(
            {ErrorCode::InvalidInput, "Set both the UGS resume receipt and its independent SHA-256 pin"});
    }

    if (!receipt)
    {
        return Result<std::optional<ResumeReceipt>>::success();
    }

    return Result<std::optional<ResumeReceipt>>::success(ResumeReceipt{std::move(*receipt), std::move(*pin)});
}
} // namespace dh::ugs

namespace dh::ugs::detail
{
constexpr auto missing_string = "Missing string in UGS target or module metadata: ";

Result<void> write_text(const fs::path &path, std::string_view data)
{
    if (data.size() > static_cast<size_t>(std::numeric_limits<std::streamsize>::max()))
    {
        return Result<void>::failure({ErrorCode::InvalidInput, "UGS receipt exceeds the supported size"});
    }

    std::ofstream file(path, std::ios::binary);
    if (!file)
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Cannot open UGS receipt for writing"});
    }

    file.write(data.data(), static_cast<std::streamsize>(data.size()));
    file.close();
    if (!file)
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Cannot write UGS receipt"});
    }

    return Result<void>::success();
}

Result<std::string_view> receipt_field(const json::Fields &fields, std::string_view key)
{
    const auto found = fields.find(key);
    if (found == fields.end())
    {
        return Result<std::string_view>::failure({ErrorCode::InvalidInput, "invalid map<K, T> key"});
    }

    return Result<std::string_view>::success(found->second);
}

Result<json::Fields> receipt_object(const json::Fields &fields, std::string_view key)
{
    auto value = receipt_field(fields, key);
    if (auto *error = value.error_if())
    {
        return Result<json::Fields>::failure(std::move(*error));
    }

    return json::json_fields(*value.value_if());
}

Result<std::uint64_t> receipt_number(const json::Fields &fields, std::string_view key)
{
    if (!fields.contains(key))
    {
        return Result<std::uint64_t>::failure({ErrorCode::InvalidInput, "invalid map<K, T> key"});
    }

    return json::unsigned_field(fields, key, "Invalid number in the pinned UGS receipt");
}

Result<std::string_view> required_string(const json::Fields &fields, std::string_view key)
{
    return json::require_string_field(fields, key, missing_string);
}

Result<bool> receipt_outside_run(const fs::path &source, const fs::path &run, const fs::path &receipt)
{
    for (const auto *root : {&source, &run})
    {
        auto inside = artifacts::contains_physical_path(*root, receipt);
        if (auto *error = inside.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        if (*inside.value_if())
        {
            return Result<bool>::success(false);
        }
    }

    return Result<bool>::success(true);
}

Result<std::string> pinned_receipt(const fs::path &root, const fs::path &output, const fs::path &receipt,
                                   std::string_view pin)
{
    std::error_code status;
    const bool canonical = receipt.is_absolute() && fs::canonical(receipt, status) == receipt;
    auto valid =
        canonical ? receipt_outside_run(root, output.parent_path(), receipt) : Result<bool>::success(false);
    if (auto *error = valid.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    if (!*valid.value_if())
    {
        return Result<std::string>::failure(
            {ErrorCode::InvalidInput,
             "UGS resume requires a bounded receipt outside the source and run roots"});
    }

    auto text = platform::read_metadata(receipt, "UGS resume receipt");
    if (!text)
    {
        return text;
    }

    const auto bytes = fs::file_size(receipt, status);
    if (status)
    {
        return Result<std::string>::failure(
            {ErrorCode::IoFailure, "Cannot measure UGS resume receipt: " + status.message()});
    }

    auto hash = artifacts::sha256(*text.value_if());
    if (auto *error = hash.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    if (text.value_if()->size() != bytes || *hash.value_if() != pin)
    {
        return Result<std::string>::failure(
            {ErrorCode::InvalidInput,
             "UGS resume receipt differs from the independent operator SHA-256 pin"});
    }

    return text;
}
} // namespace dh::ugs::detail
