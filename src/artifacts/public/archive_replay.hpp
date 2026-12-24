#pragma once

#include <artifacts/models/file_evidence.hpp>
#include <optional>

namespace dh::artifacts
{
struct ArchiveDropReceipt
{
    std::string key;
    std::string manifest;
    std::string prefix;

    std::string serialize(std::string_view predecessor) const;
    Result<std::optional<std::string>> predecessor(std::string_view receipt, std::string_view label) const;
};

struct ArchiveReplayReadback
{
    std::function<Result<std::string>(size_t)> receipt;
    std::function<Result<void>(const std::function<Result<void>(const std::filesystem::path &)> &)>
        visit_entries;
    std::function<Result<std::string>(size_t)> manifest;
    std::function<Result<FileEvidence>()> archive;
};

Result<std::optional<std::string>> verify_archive_replay(const ArchiveDropReceipt &receipt,
                                                         const FileEvidence &expected,
                                                         const ArchiveReplayReadback &readback,
                                                         const std::filesystem::path &archive_name,
                                                         const std::filesystem::path &directory);
} // namespace dh::artifacts
