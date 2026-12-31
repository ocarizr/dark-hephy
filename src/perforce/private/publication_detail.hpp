#pragma once

#include "provider_detail.hpp"

namespace dh::source_control::detail
{
inline constexpr unsigned archive_timeout_ms = 4 * 60 * 60 * 1000u;
inline constexpr std::string_view marker = "darkhephy-archive-v1";

struct Head
{
    std::int64_t revision;
    std::int64_t change;
    bool operator==(const Head &) const = default;
};

struct ArchiveEvidence
{
    artifacts::ArchiveVersion version;
    artifacts::FileEvidence file;
    bool operator==(const ArchiveEvidence &) const = default;
};

struct PendingArchive
{
    std::string change;
    ArchiveEvidence evidence;
};

std::string description(const ArchiveEvidence &evidence);
Result<std::optional<ArchiveEvidence>> parse_archive_description(std::string_view desc);
Result<artifacts::EditorArchiveDecision> archive_decision(const artifacts::ArchiveVersion &candidate,
                                                          const artifacts::ArchiveVersion &previous);
Result<PendingArchive> prepare_submit(const Client &client, const std::string &path, const fs::path &local,
                                      const fs::path &archive, const std::optional<Head> &head,
                                      const ArchiveEvidence &candidate, const fs::path &scratch,
                                      const std::function<dh::Result<void>()> &checkpoint);
// The caller supplies a client already bound to the granted depot path.
Result<std::string> publish_bound_archive(const Client &client, const std::string &path,
                                          const fs::path &archive, const ArchiveEvidence &evidence,
                                          const fs::path &scratch,
                                          const std::function<Result<void>()> &checkpoint);
} // namespace dh::source_control::detail
