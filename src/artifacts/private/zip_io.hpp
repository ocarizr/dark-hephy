#pragma once

#include "zip_records.hpp"
#include <artifacts/contracts/file_readback.hpp>
#include <memory>
#include <span>

namespace dh::artifacts
{
class ZipInput
{
  public:
    virtual ~ZipInput() = default;
    virtual Result<void> read(std::span<unsigned char> bytes) = 0;
    virtual Result<void> require_end() = 0;
    virtual std::string label() const = 0;
};

class ZipOutput
{
  public:
    virtual ~ZipOutput() = default;
    virtual Result<std::uint64_t> position() = 0;
    virtual Result<void> seek(std::uint64_t offset) = 0;
    virtual Result<void> write(std::span<const unsigned char> bytes) = 0;
    virtual Result<void> flush() = 0;

    Result<void> write_record(const ZipRecord &record)
    {
        return write(record.bytes);
    }
};

class ZipHashes
{
  public:
    virtual ~ZipHashes() = default;
    virtual Result<std::unique_ptr<FileHash>> open_hash() const = 0;
};

class ZipSources : public ZipHashes
{
  public:
    virtual Result<std::unique_ptr<ZipInput>> open(std::string_view name) const = 0;
};

Result<void> generate_zip(ZipOutput &output, const ZipSources &sources, const FileInventory &inventory,
                          const std::function<dh::Result<void>()> &checkpoint);

Result<FileEvidence> verify_archive_bytes(ZipInput &input, const ZipHashes &hashes,
                                          const FileInventory &inventory,
                                          const std::function<dh::Result<void>()> &checkpoint);

Result<FileEvidence> read_zip(const platform::windows_files::File &input, const std::filesystem::path &path,
                              const FileInventory &inventory,
                              const std::function<Result<void>()> &checkpoint);
Result<FileEvidence> write_zip(const platform::windows_files::File &file, const std::filesystem::path &path,
                               const std::filesystem::path &stage, const FileInventory &inventory,
                               const std::function<Result<void>()> &checkpoint);
} // namespace dh::artifacts
