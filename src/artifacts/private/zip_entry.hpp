#pragma once

#include "zip_io.hpp"
#include <algorithm>

namespace dh::artifacts
{
inline constexpr size_t zip_buffer_bytes = 1024 * 1024;

class EntryDigest
{
  public:
    explicit EntryDigest(std::unique_ptr<FileHash> hash);
    Result<void> add(std::span<const unsigned char> bytes);
    Result<std::uint32_t> verify(const FileEvidence &evidence, std::string_view name);

  private:
    std::unique_ptr<FileHash> hash;
    std::uint32_t crc = UINT32_MAX;
};

template <class Transfer>
Result<void> transfer_entry(std::span<unsigned char> buffer, std::uint64_t bytes,
                            const std::function<dh::Result<void>()> &checkpoint, const Transfer &transfer)
{
    while (bytes != 0)
    {
        if (checkpoint)
        {
            auto permitted = checkpoint();
            if (!permitted)
            {
                return permitted;
            }
        }

        const auto chunk = static_cast<size_t>(std::min<std::uint64_t>(bytes, buffer.size()));
        auto transferred = transfer(buffer.first(chunk));
        if (!transferred)
        {
            return transferred;
        }

        bytes -= chunk;
    }

    return Result<void>::success();
}

} // namespace dh::artifacts
