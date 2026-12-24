#pragma once

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <result/result.hpp>
#include <source_evidence/query.hpp>
#include <string>
#include <string_view>

namespace dh::artifacts
{
class ZipExport;
struct ArchiveVersion;
} // namespace dh::artifacts

namespace dh::source_control
{
struct Revision
{
    std::int64_t number;
    std::int64_t change;
    std::string type{};
    bool operator==(const Revision &) const = default;
};

using Revisions = std::map<std::string, Revision, std::less<>>;

inline Snapshot qualify_snapshot(const Revisions &have, const Revisions &expected, std::int64_t change,
                                 std::optional<std::int64_t> code_change, bool modified)
{
    if (have.empty() || have != expected || change <= 0 ||
        (code_change && (*code_change <= 0 || *code_change > change)) ||
        std::ranges::any_of(have, [change](const auto &row) {
            const auto &revision = row.second;
            return revision.number <= 0 || revision.change <= 0 || revision.change > change;
        }))
    {
        return {.state = State::Inconsistent,
                .diagnostic = "Perforce have revisions do not match a complete submitted snapshot"};
    }

    if (modified)
    {
        return {.state = State::Modified,
                .change = change,
                .code_change = code_change,
                .diagnostic = "Perforce scope contains opened files or local differences"};
    }

    return {.state = State::Verified, .change = change, .code_change = code_change};
}

Result<bool> perforce_selected(const std::filesystem::path &path, bool git_detected,
                               bool permit_external_git = false);

Result<EditorSource> inspect_ugs_source(const std::filesystem::path &project,
                                        const std::filesystem::path &root, GitRevisionView expected_engine);

Result<UgsApplicationSource> materialize_ugs_application(const std::filesystem::path &root,
                                                         GitRevisionView expected_engine,
                                                         const std::filesystem::path &work = {},
                                                         const std::function<void()> &checkpoint = {});
Result<void> validate_archive_publication_grant(std::string_view depot_path,
                                                const std::filesystem::path &output);
Result<std::string> publish_archive(std::string_view depot_path, const artifacts::ZipExport &archive,
                                    const artifacts::ArchiveVersion &version,
                                    const std::filesystem::path &scratch,
                                    const std::function<void()> &checkpoint = {});
Snapshot inspect_perforce_project(const std::filesystem::path &project);
Result<std::optional<EngineImport>> inspect_perforce_engine(const std::filesystem::path &root,
                                                            GitRevisionView expected_engine);
} // namespace dh::source_control
