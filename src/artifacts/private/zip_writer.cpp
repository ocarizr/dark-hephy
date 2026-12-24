#include "zip_entry.hpp"

namespace dh::artifacts
{
namespace
{
Result<void> write_entry(ZipOutput &output, const ZipSources &sources, const FileEvidence &evidence,
                         ZipEntry &entry, std::span<unsigned char> buffer,
                         const std::function<Result<void>()> &checkpoint)
{
    auto input = sources.open(entry.name);
    if (auto *error = input.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto header = output.write_record(entry_record(entry, false));
    if (!header)
    {
        return header;
    }

    auto hash = sources.open_hash();
    if (auto *error = hash.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    EntryDigest digest(std::move(*hash.value_if()));
    auto transferred = transfer_entry(buffer, entry.bytes, checkpoint, [&](auto chunk) {
        auto read = (*input.value_if())->read(chunk);
        if (!read)
        {
            return read;
        }

        auto hashed = digest.add(chunk);
        if (!hashed)
        {
            return hashed;
        }

        return output.write(chunk);
    });
    if (!transferred)
    {
        return transferred;
    }

    auto complete = (*input.value_if())->require_end();
    if (!complete)
    {
        return complete;
    }

    auto crc_value = digest.verify(evidence, entry.name);
    if (auto *error = crc_value.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    entry.crc = *crc_value.value_if();
    auto end = output.position();
    if (auto *error = end.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto sought = output.seek(entry.offset + local_crc_offset);
    if (!sought)
    {
        return sought;
    }

    ZipRecord crc;
    crc.dword(entry.crc);
    auto written = output.write_record(crc);
    if (!written)
    {
        return written;
    }

    return output.seek(*end.value_if());
}
} // namespace

Result<void> generate_zip(ZipOutput &output, const ZipSources &sources, const FileInventory &inventory,
                          const std::function<Result<void>()> &checkpoint)
{
    std::vector<ZipEntry> entries;
    entries.reserve(inventory.size());
    std::vector<unsigned char> buffer(zip_buffer_bytes);
    for (const auto &[name, evidence] : inventory)
    {
        if (checkpoint)
        {
            auto ready = checkpoint();
            if (!ready)
            {
                return ready;
            }
        }

        auto offset = output.position();
        if (auto *error = offset.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        ZipEntry entry{name, evidence.bytes, *offset.value_if()};
        auto written = write_entry(output, sources, evidence, entry, buffer, checkpoint);
        if (!written)
        {
            return written;
        }

        entries.push_back(entry);
    }

    auto central_start = output.position();
    if (auto *error = central_start.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    for (const auto &entry : entries)
    {
        if (checkpoint)
        {
            auto ready = checkpoint();
            if (!ready)
            {
                return ready;
            }
        }

        auto written = output.write_record(entry_record(entry, true));
        if (!written)
        {
            return written;
        }
    }

    auto end = output.position();
    if (auto *error = end.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto terminated =
        output.write_record(end_records(entries.size(), *central_start.value_if(), *end.value_if()));
    if (!terminated)
    {
        return terminated;
    }

    return output.flush();
}
} // namespace dh::artifacts
