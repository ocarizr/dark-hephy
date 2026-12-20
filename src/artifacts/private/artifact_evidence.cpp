#include "artifact_evidence.hpp"
#include <vector>

namespace dh::artifacts
{
FileEvidence stream_evidence(const EvidenceStream &stream, FileHash &hash,
                             const std::function<void()> &checkpoint)
{
    constexpr size_t copy_buffer_bytes = 1024 * 1024;
    std::vector<unsigned char> buffer(copy_buffer_bytes);
    std::uint64_t bytes = 0;
    for (;;)
    {
        if (checkpoint)
        {
            checkpoint();
        }

        const auto count = stream.read(buffer);
        if (!count)
        {
            break;
        }

        const auto chunk = std::span(buffer).first(count);
        hash.add(chunk);
        bytes += count;
        if (stream.write)
        {
            stream.write(chunk);
        }
    }

    if (stream.flush)
    {
        stream.flush();
    }

    return {bytes, hash.finish()};
}
} // namespace dh::artifacts
