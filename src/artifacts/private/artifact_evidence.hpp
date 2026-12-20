#pragma once

#include "darkhephy/artifacts/artifact_file_evidence.hpp"
#include <span>

namespace dh::artifacts
{
class FileHash
{
  public:
    virtual ~FileHash() = default;
    virtual void add(std::span<const unsigned char> bytes) = 0;
    virtual std::string finish() = 0;
};

struct EvidenceStream
{
    std::function<size_t(std::span<unsigned char>)> read;
    std::function<void(std::span<const unsigned char>)> write;
    std::function<void()> flush;
};

FileEvidence stream_evidence(const EvidenceStream &stream, FileHash &hash,
                             const std::function<void()> &checkpoint);
} // namespace dh::artifacts
