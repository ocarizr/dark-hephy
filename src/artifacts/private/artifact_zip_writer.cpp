#include "artifact_zip_entry.hpp"

namespace dh::artifacts
{
void generate_zip(ZipOutput &output, const ZipSources &sources, const FileInventory &inventory,
                  const std::function<void()> &checkpoint)
{
    std::vector<ZipEntry> entries;
    entries.reserve(inventory.size());
    std::vector<unsigned char> buffer(zip_buffer_bytes);
    for (const auto &[name, evidence] : inventory)
    {
        if (checkpoint)
        {
            checkpoint();
        }

        const auto input = sources.open(name);
        ZipEntry entry{name, evidence.bytes, output.position()};
        output.write_record(entry_record(entry, false));
        EntryDigest digest(sources);
        transfer_entry(buffer, entry.bytes, checkpoint, [&](auto chunk) {
            input->read(chunk);
            digest.add(chunk);
            output.write(chunk);
        });
        input->require_end();
        entry.crc = digest.verify(evidence, name);
        const auto end = output.position();
        output.seek(entry.offset + local_crc_offset);
        ZipRecord crc;
        crc.dword(entry.crc);
        output.write_record(crc);
        output.seek(end);
        entries.push_back(entry);
    }

    const auto central_start = output.position();
    for (const auto &entry : entries)
    {
        if (checkpoint)
        {
            checkpoint();
        }

        output.write_record(entry_record(entry, true));
    }

    output.write_record(end_records(entries.size(), central_start, output.position()));
    output.flush();
}
} // namespace dh::artifacts
