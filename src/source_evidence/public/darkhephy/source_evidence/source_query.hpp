#pragma once
#include <darkhephy/source_evidence/git_revision.hpp>
#include <darkhephy/source_evidence/source_snapshot.hpp>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>

namespace dh::source_control
{
enum class Cleanliness
{
    Unknown,
    Clean,
    Dirty,
};

inline std::string_view cleanliness_name(Cleanliness status)
{
    switch (status)
    {
    case Cleanliness::Clean:
        return "clean";
    case Cleanliness::Dirty:
        return "dirty";
    case Cleanliness::Unknown:
        return "unknown";
    }

    throw std::invalid_argument("Unknown Git workspace cleanliness");
}

struct GitWorkspace
{
    std::optional<std::string> revision{};
    Cleanliness cleanliness = Cleanliness::Unknown;
};

struct ProjectSource
{
    std::optional<std::string> git_revision{};
    std::optional<Snapshot> perforce{};
    std::optional<GitWorkspace> workspace{};

    std::optional<std::string> revision() const
    {
        return perforce ? perforce->revision() : git_revision;
    }
};

enum class ProjectInspection
{
    Revision,
    Workspace,
};

struct ProjectQuery
{
    const std::filesystem::path &descriptor;
    ProjectInspection inspection = ProjectInspection::Revision;
};

struct EngineQuery
{
    const std::filesystem::path &root;
    GitRevisionView pinned_revision;
};

struct EngineSource
{
    std::optional<std::string> revision{};
    std::optional<EngineImport> perforce_import{};
};

struct UgsApplicationSource
{
    std::int64_t change;
    std::string branch;
    std::string inputs_sha256;
    std::string channel_sha256;
    bool operator==(const UgsApplicationSource &) const = default;
};

struct EditorQuery
{
    const std::filesystem::path &project;
    const std::filesystem::path &root;
    GitRevisionView pinned_revision;
};

struct UgsApplicationQuery
{
    const std::filesystem::path &root;
    GitRevisionView pinned_revision;
    const std::filesystem::path &work;
    const std::function<void()> &checkpoint;
};

using InspectEditor = EditorSource (*)(EditorQuery);
using MaterializeUgsApplication = UgsApplicationSource (*)(UgsApplicationQuery);
using InspectEngine = EngineSource (*)(EngineQuery);
using InspectProject = ProjectSource (*)(ProjectQuery);
} // namespace dh::source_control

namespace dh
{
using GitWorkspace = source_control::GitWorkspace;
using source_control::cleanliness_name;
} // namespace dh
