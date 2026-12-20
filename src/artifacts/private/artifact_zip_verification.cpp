#include "artifact_zip_entry.hpp"
#include <stdexcept>

namespace dh::artifacts
{
namespace
{
class ZipReader
{
  public:
    ZipReader(ZipInput &input, const ZipHashes &hashes) : input(input), hash(hashes.open_hash())
    {
    }

    void read(std::span<unsigned char> bytes)
    {
        input.read(bytes);
        hash->add(bytes);
        position += bytes.size();
    }

    void expect(const ZipRecord &expected)
    {
        std::vector<unsigned char> actual(expected.bytes.size());
        read(actual);
        if (actual != expected.bytes)
        {
            throw std::runtime_error("ZIP structure does not match the inventory: " + input.label());
        }
    }

    FileEvidence finish()
    {
        input.require_end();
        return {position, hash->finish()};
    }

    std::uint64_t position = 0;

  private:
    ZipInput &input;
    std::unique_ptr<FileHash> hash;
};

} // namespace

FileEvidence verify_archive_bytes(ZipInput &input, const ZipHashes &hashes, const FileInventory &inventory,
                                  const std::function<void()> &checkpoint)
{
    ZipReader reader(input, hashes);
    std::vector<ZipEntry> entries;
    entries.reserve(inventory.size());
    std::vector<unsigned char> buffer(zip_buffer_bytes);
    // Walk records from byte zero using independently known names and sizes. ZIP offsets
    // and lengths are never trusted for reads. Every central and end record is checked.
    for (const auto &[name, evidence] : inventory)
    {
        if (checkpoint)
        {
            checkpoint();
        }

        ZipEntry entry{name, evidence.bytes, reader.position};
        auto expected = entry_record(entry, false);
        std::vector<unsigned char> header(expected.bytes.size());
        reader.read(header);
        const auto crc_bytes = std::span(header).subspan<local_crc_offset, sizeof(entry.crc)>();
        for (size_t byte = 0; byte != crc_bytes.size(); ++byte)
        {
            entry.crc |= static_cast<std::uint32_t>(crc_bytes[byte]) << (byte * 8);
        }

        expected = entry_record(entry, false);
        if (header != expected.bytes)
        {
            throw std::runtime_error("Invalid ZIP local record: " + std::string(name));
        }

        EntryDigest digest(hashes);
        transfer_entry(buffer, entry.bytes, checkpoint, [&](auto chunk) {
            reader.read(chunk);
            digest.add(chunk);
        });
        if (entry.crc != digest.verify(evidence, name))
        {
            throw std::runtime_error("ZIP entry CRC mismatch: " + std::string(name));
        }

        entries.push_back(entry);
    }

    const auto central_start = reader.position;
    for (const auto &entry : entries)
    {
        if (checkpoint)
        {
            checkpoint();
        }

        reader.expect(entry_record(entry, true));
    }

    reader.expect(end_records(entries.size(), central_start, reader.position));
    return reader.finish();
}
} // namespace dh::artifacts
