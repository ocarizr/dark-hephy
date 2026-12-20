#pragma once

#include "darkhephy/artifacts/contracts/file_readback.hpp"
#include <span>

namespace dh::artifacts
{
struct EvidenceStream
{
    std::function<size_t(std::span<unsigned char>)> read;
    std::function<void(std::span<const unsigned char>)> write;
    std::function<void()> flush;
};

FileEvidence stream_evidence(const EvidenceStream &stream, FileHash &hash,
                             const std::function<void()> &checkpoint);
} // namespace dh::artifacts
