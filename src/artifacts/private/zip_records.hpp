#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace dh::artifacts
{
inline constexpr std::uint16_t zip16_limit = UINT16_MAX;
inline constexpr size_t local_crc_offset = 14;

struct ZipEntry
{
    std::string_view name;
    std::uint64_t bytes;
    std::uint64_t offset;
    std::uint32_t crc = 0;
};

class ZipRecord
{
  public:
    void word(std::uint16_t value)
    {
        integer(value);
    }

    void dword(std::uint32_t value)
    {
        integer(value);
    }

    void qword(std::uint64_t value)
    {
        integer(value);
    }

    void name(std::string_view value)
    {
        bytes.insert(bytes.end(), value.begin(), value.end());
    }

    std::vector<unsigned char> bytes;

  private:
    template <class UInt> void integer(UInt value)
    {
        for (size_t byte = 0; byte != sizeof(UInt); ++byte)
        {
            bytes.push_back(static_cast<unsigned char>(value & 0xff));
            value >>= 8;
        }
    }
};

ZipRecord entry_record(const ZipEntry &entry, bool central);
ZipRecord end_records(size_t count, std::uint64_t start, std::uint64_t end);
} // namespace dh::artifacts
