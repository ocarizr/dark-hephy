#pragma once

#include "artifact_evidence.hpp"
#include "artifact_zip_records.hpp"
#include <memory>
#include <span>

namespace dh::artifacts
{
class ZipInput
{
  public:
    virtual ~ZipInput() = default;
    virtual void read(std::span<unsigned char> bytes) = 0;
    virtual void require_end() = 0;
    virtual std::string label() const = 0;
};

class ZipOutput
{
  public:
    virtual ~ZipOutput() = default;
    virtual std::uint64_t position() = 0;
    virtual void seek(std::uint64_t offset) = 0;
    virtual void write(std::span<const unsigned char> bytes) = 0;
    virtual void flush() = 0;

    void write_record(const ZipRecord &record)
    {
        write(record.bytes);
    }
};

class ZipHashes
{
  public:
    virtual ~ZipHashes() = default;
    virtual std::unique_ptr<FileHash> open_hash() const = 0;
};

class ZipSources : public ZipHashes
{
  public:
    virtual std::unique_ptr<ZipInput> open(std::string_view name) const = 0;
};

void generate_zip(ZipOutput &output, const ZipSources &sources, const FileInventory &inventory,
                  const std::function<void()> &checkpoint);

FileEvidence verify_archive_bytes(ZipInput &input, const ZipHashes &hashes, const FileInventory &inventory,
                                  const std::function<void()> &checkpoint);
} // namespace dh::artifacts
