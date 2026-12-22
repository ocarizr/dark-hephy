#pragma once
#include <cstdint>
#include <optional>
#include <stdexcept>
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

inline std::string_view state_name(State state)
{
    switch (state)
    {
    case State::Verified:
        return "verified";
    case State::Modified:
        return "modified";
    case State::Inconsistent:
        return "inconsistent";
    case State::Unavailable:
        return "unavailable";
    }

    throw std::invalid_argument("Unknown source snapshot state");
}

struct Snapshot
{
    State state = State::Unavailable;
    std::optional<std::int64_t> change{};
    std::optional<std::int64_t> code_change{};
    std::string diagnostic{};

    std::optional<std::string> revision() const
    {
        return state == State::Verified && change ? std::optional(std::to_string(*change)) : std::nullopt;
    }

    bool operator==(const Snapshot &) const = default;
};

struct EngineImport
{
    std::string revision;
    std::int64_t change;
    std::string attestation_sha256;
    bool operator==(const EngineImport &) const = default;
};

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
} // namespace dh::source_control

namespace dh
{
using EditorSourceEvidence = source_control::EditorSource;
using SourceSnapshot = source_control::Snapshot;
using SourceSnapshotState = source_control::State;
} // namespace dh
