#include "artifact_zip_records.hpp"
#include <algorithm>

namespace dh::artifacts
{
namespace
{
// Stored entries have a canonical layout. Sizes equal the uncompressed sizes,
// names use UTF-8, and timestamps are fixed to the first valid DOS date.
constexpr std::uint32_t local_signature = 0x04034b50;
constexpr std::uint32_t central_signature = 0x02014b50;
constexpr std::uint32_t zip64_end_signature = 0x06064b50;
constexpr std::uint32_t zip64_locator_signature = 0x07064b50;
constexpr std::uint32_t end_signature = 0x06054b50;
constexpr std::uint16_t zip_version = 20;
constexpr std::uint16_t zip64_version = 45;
constexpr std::uint16_t utf8_flag = 1 << 11;
constexpr std::uint16_t stored_method = 0;
constexpr std::uint16_t first_dos_date = (1 << 5) | 1;
constexpr std::uint16_t zip64_extra_id = 1;
constexpr std::uint32_t zip32_limit = UINT32_MAX;
constexpr std::uint64_t zip64_end_body_bytes = 44;
} // namespace

ZipRecord entry_record(const ZipEntry &entry, bool central)
{
    const bool large_size = entry.bytes >= zip32_limit;
    const bool large_offset = central && entry.offset >= zip32_limit;
    const auto version = large_size || large_offset ? zip64_version : zip_version;
    const auto extra_data = static_cast<std::uint16_t>((large_size ? 2 * sizeof(std::uint64_t) : 0) +
                                                       (large_offset ? sizeof(std::uint64_t) : 0));
    const auto size_field = large_size ? zip32_limit : static_cast<std::uint32_t>(entry.bytes);
    ZipRecord record;
    record.dword(central ? central_signature : local_signature);
    if (central)
    {
        record.word(version); // Created on a DOS-compatible system.
    }

    record.word(version);
    record.word(utf8_flag);
    record.word(stored_method);
    record.word(0); // DOS time.
    record.word(first_dos_date);
    record.dword(entry.crc);
    record.dword(size_field);
    record.dword(size_field);
    record.word(static_cast<std::uint16_t>(entry.name.size()));
    record.word(extra_data ? static_cast<std::uint16_t>(2 * sizeof(std::uint16_t) + extra_data) : 0);
    if (central)
    {
        record.word(0);  // Comment length.
        record.word(0);  // Disk number.
        record.word(0);  // Internal attributes.
        record.dword(0); // External attributes. All members are regular files.
        record.dword(large_offset ? zip32_limit : static_cast<std::uint32_t>(entry.offset));
    }

    record.name(entry.name);
    if (extra_data)
    {
        record.word(zip64_extra_id);
        record.word(extra_data);
    }

    if (large_size)
    {
        record.qword(entry.bytes);
        record.qword(entry.bytes);
    }

    if (large_offset)
    {
        record.qword(entry.offset);
    }

    return record;
}

ZipRecord end_records(size_t count, std::uint64_t start, std::uint64_t end)
{
    const auto size = end - start;
    ZipRecord record;
    if (count >= zip16_limit || size >= zip32_limit || start >= zip32_limit)
    {
        record.dword(zip64_end_signature);
        record.qword(zip64_end_body_bytes);
        record.word(zip64_version);
        record.word(zip64_version);
        record.dword(0); // This disk.
        record.dword(0); // Central directory disk.
        record.qword(count);
        record.qword(count);
        record.qword(size);
        record.qword(start);
        record.dword(zip64_locator_signature);
        record.dword(0); // End record disk.
        record.qword(end);
        record.dword(1); // Total disks.
    }

    const auto short_count = static_cast<std::uint16_t>(std::min<size_t>(count, zip16_limit));
    record.dword(end_signature);
    record.word(0);
    record.word(0);
    record.word(short_count);
    record.word(short_count);
    record.dword(static_cast<std::uint32_t>(std::min<std::uint64_t>(size, zip32_limit)));
    record.dword(static_cast<std::uint32_t>(std::min<std::uint64_t>(start, zip32_limit)));
    record.word(0); // Archive comment length.
    return record;
}
} // namespace dh::artifacts
