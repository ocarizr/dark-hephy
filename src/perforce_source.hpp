#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace dh::source_control
{
enum class State
{
    Verified,
    Modified,
    Inconsistent,
    Unavailable,
};

struct Revision
{
    std::int64_t number;
    std::int64_t change;
    std::string type{};
    bool operator==(const Revision &) const = default;
};

using Revisions = std::map<std::string, Revision, std::less<>>;

struct Snapshot
{
    State state = State::Unavailable;
    std::optional<std::int64_t> change{};
    std::optional<std::int64_t> code_change{};
    std::string diagnostic{};

    std::optional<std::string> revision() const;
    bool operator==(const Snapshot &) const = default;
};

struct EngineImport
{
    std::string revision;
    std::int64_t change;
    std::string attestation_sha256;
    bool operator==(const EngineImport &) const = default;
};

Snapshot qualify_snapshot(const Revisions &have, const Revisions &expected, std::int64_t change,
                          std::optional<std::int64_t> code_change, bool modified);
std::string_view state_name(State state);
bool perforce_selected(const std::filesystem::path &path, bool git_detected,
                       bool permit_external_git = false);

struct EditorSource
{
    std::int64_t stream_change;
    std::int64_t code_change;
    std::string branch;
    Snapshot project;
    EngineImport engine;
    std::string build_inputs_sha256;
    bool operator==(const EditorSource &) const = default;
};

EditorSource inspect_ugs_source(const std::filesystem::path &project, const std::filesystem::path &root);
Snapshot inspect_perforce_project(const std::filesystem::path &project);
std::optional<EngineImport> inspect_perforce_engine(const std::filesystem::path &root);
} // namespace dh::source_control
