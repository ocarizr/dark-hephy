#include "artifact_zip_entry.hpp"
#include <array>
#include <stdexcept>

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

EntryDigest::EntryDigest(const ZipHashes &hashes) : hash(hashes.open_hash())
{
}

void EntryDigest::add(std::span<const unsigned char> bytes)
{
    hash->add(bytes);
    for (const auto byte : bytes)
    {
        crc = (crc >> 8) ^ crc_table[(crc ^ byte) & 0xff];
    }
}

std::uint32_t EntryDigest::verify(const FileEvidence &evidence, std::string_view name)
{
    if (hash->finish() != evidence.sha256)
    {
        throw std::runtime_error("ZIP entry digest mismatch: " + std::string(name));
    }

    return ~crc;
}
} // namespace dh::artifacts
