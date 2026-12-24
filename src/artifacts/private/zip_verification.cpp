#include "zip_entry.hpp"

namespace dh::artifacts
{
namespace
{
class ZipReader
{
  public:
    ZipReader(ZipInput &input, std::unique_ptr<FileHash> hash) : input(input), hash(std::move(hash))
    {
    }

    Result<void> read(std::span<unsigned char> bytes)
    {
        auto received = input.read(bytes);
        if (!received)
        {
            return received;
        }

        auto hashed = hash->add(bytes);
        if (!hashed)
        {
            return hashed;
        }

        position += bytes.size();
        return Result<void>::success();
    }

    Result<void> expect(const ZipRecord &expected)
    {
        std::vector<unsigned char> actual(expected.bytes.size());
        auto received = read(actual);
        if (!received)
        {
            return received;
        }

        if (actual != expected.bytes)
        {
            return Result<void>::failure({ErrorCode::DependencyFailure,
                                          "ZIP structure does not match the inventory: " + input.label()});
        }

        return Result<void>::success();
    }

    Result<FileEvidence> finish()
    {
        auto finished = input.require_end();
        if (auto *error = finished.error_if())
        {
            return Result<FileEvidence>::failure(std::move(*error));
        }

        auto digest = hash->finish();
        if (auto *error = digest.error_if())
        {
            return Result<FileEvidence>::failure(std::move(*error));
        }

        return Result<FileEvidence>::success(FileEvidence{position, std::move(*digest.value_if())});
    }

    std::uint64_t position = 0;

  private:
    ZipInput &input;
    std::unique_ptr<FileHash> hash;
};

Result<void> verify_entry(ZipReader &reader, const ZipHashes &hashes, const FileEvidence &evidence,
                          ZipEntry &entry, std::span<unsigned char> buffer,
                          const std::function<Result<void>()> &checkpoint)
{
    auto expected = entry_record(entry, false);
    std::vector<unsigned char> header(expected.bytes.size());
    auto received = reader.read(header);
    if (!received)
    {
        return received;
    }

    const auto crc_bytes = std::span(header).subspan<local_crc_offset, sizeof(entry.crc)>();
    for (size_t byte = 0; byte != crc_bytes.size(); ++byte)
    {
        entry.crc |= static_cast<std::uint32_t>(crc_bytes[byte]) << (byte * 8);
    }

    expected = entry_record(entry, false);
    if (header != expected.bytes)
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "Invalid ZIP local record: " + std::string(entry.name)});
    }

    auto hash = hashes.open_hash();
    if (auto *error = hash.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    EntryDigest digest(std::move(*hash.value_if()));
    auto transferred = transfer_entry(buffer, entry.bytes, checkpoint, [&](auto chunk) {
        auto read = reader.read(chunk);
        if (!read)
        {
            return read;
        }

        return digest.add(chunk);
    });
    if (!transferred)
    {
        return transferred;
    }

    auto crc = digest.verify(evidence, entry.name);
    if (auto *error = crc.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (entry.crc != *crc.value_if())
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "ZIP entry CRC mismatch: " + std::string(entry.name)});
    }

    return Result<void>::success();
}
} // namespace

Result<FileEvidence> verify_archive_bytes(ZipInput &input, const ZipHashes &hashes,
                                          const FileInventory &inventory,
                                          const std::function<Result<void>()> &checkpoint)
{
    auto hash = hashes.open_hash();
    if (auto *error = hash.error_if())
    {
        return Result<FileEvidence>::failure(std::move(*error));
    }

    ZipReader reader(input, std::move(*hash.value_if()));
    std::vector<ZipEntry> entries;
    entries.reserve(inventory.size());
    std::vector<unsigned char> buffer(zip_buffer_bytes);
    // Walk records from byte zero using independently known names and sizes. ZIP offsets
    // and lengths are never trusted for reads. Every central and end record is checked.
    for (const auto &[name, evidence] : inventory)
    {
        if (checkpoint)
        {
            auto ready = checkpoint();
            if (auto *error = ready.error_if())
            {
                return Result<FileEvidence>::failure(std::move(*error));
            }
        }

        ZipEntry entry{name, evidence.bytes, reader.position};
        auto verified = verify_entry(reader, hashes, evidence, entry, buffer, checkpoint);
        if (auto *error = verified.error_if())
        {
            return Result<FileEvidence>::failure(std::move(*error));
        }

        entries.push_back(entry);
    }

    const auto central_start = reader.position;
    for (const auto &entry : entries)
    {
        if (checkpoint)
        {
            auto ready = checkpoint();
            if (auto *error = ready.error_if())
            {
                return Result<FileEvidence>::failure(std::move(*error));
            }
        }

        auto record = reader.expect(entry_record(entry, true));
        if (auto *error = record.error_if())
        {
            return Result<FileEvidence>::failure(std::move(*error));
        }
    }

    auto end = reader.expect(end_records(entries.size(), central_start, reader.position));
    if (auto *error = end.error_if())
    {
        return Result<FileEvidence>::failure(std::move(*error));
    }

    return reader.finish();
}
} // namespace dh::artifacts
