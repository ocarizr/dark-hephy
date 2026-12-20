#pragma once

#include "artifact_zip_io.hpp"
#include <algorithm>

namespace dh::artifacts
{
inline constexpr size_t zip_buffer_bytes = 1024 * 1024;

class EntryDigest
{
  public:
    explicit EntryDigest(const ZipHashes &hashes);
    void add(std::span<const unsigned char> bytes);
    std::uint32_t verify(const FileEvidence &evidence, std::string_view name);

  private:
    std::unique_ptr<FileHash> hash;
    std::uint32_t crc = UINT32_MAX;
};

template <class Transfer>
void transfer_entry(std::span<unsigned char> buffer, std::uint64_t bytes,
                    const std::function<void()> &checkpoint, const Transfer &transfer)
{
    while (bytes != 0)
    {
        if (checkpoint)
        {
            checkpoint();
        }

        const auto chunk = static_cast<size_t>(std::min<std::uint64_t>(bytes, buffer.size()));
        transfer(buffer.first(chunk));
        bytes -= chunk;
    }
}

} // namespace dh::artifacts
