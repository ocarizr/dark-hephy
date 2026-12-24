#include "zip_entry.hpp"
#include <array>

namespace dh::artifacts
{
namespace
{
constexpr std::uint32_t crc_polynomial = 0xedb88320;

constexpr auto crc_table = [] {
    std::array<std::uint32_t, 256> table{};
    std::uint32_t index = 0;
    for (auto &entry : table)
    {
        auto crc = index++;
        for (int bit = 0; bit != 8; ++bit)
        {
            crc = (crc >> 1) ^ ((crc & 1) ? crc_polynomial : 0);
        }

        entry = crc;
    }

    return table;
}();

} // namespace

EntryDigest::EntryDigest(std::unique_ptr<FileHash> hash) : hash(std::move(hash))
{
}

Result<void> EntryDigest::add(std::span<const unsigned char> bytes)
{
    auto added = hash->add(bytes);
    if (!added)
    {
        return added;
    }

    for (const auto byte : bytes)
    {
        crc = (crc >> 8) ^ crc_table[(crc ^ byte) & 0xff];
    }

    return Result<void>::success();
}

Result<std::uint32_t> EntryDigest::verify(const FileEvidence &evidence, std::string_view name)
{
    auto digest = hash->finish();
    if (auto *error = digest.error_if())
    {
        return Result<std::uint32_t>::failure(std::move(*error));
    }

    if (*digest.value_if() != evidence.sha256)
    {
        return Result<std::uint32_t>::failure(
            {ErrorCode::DependencyFailure, "ZIP entry digest mismatch: " + std::string(name)});
    }

    return Result<std::uint32_t>::success(~crc);
}
} // namespace dh::artifacts
