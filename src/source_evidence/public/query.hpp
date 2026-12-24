#pragma once
#include <filesystem>
#include <functional>
#include <optional>
#include <result/result.hpp>
#include <source_evidence/git_revision.hpp>
#include <source_evidence/snapshot.hpp>
#include <string>

namespace dh::source_control
{
enum class Cleanliness
{
    Unknown,
    Clean,
    Dirty,
};

inline Result<std::string_view> cleanliness_name(Cleanliness status)
{
    switch (status)
    {
    case Cleanliness::Clean:
        return Result<std::string_view>::success("clean");
    case Cleanliness::Dirty:
        return Result<std::string_view>::success("dirty");
    case Cleanliness::Unknown:
        return Result<std::string_view>::success("unknown");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidInput, "Unknown Git workspace cleanliness"});
}

struct GitWorkspace
{
    std::optional<std::string> revision{};
    Cleanliness cleanliness = Cleanliness::Unknown;
    std::optional<Error> observation_error{};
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

struct UgsApplicationQuery
{
    const std::filesystem::path &root;
    GitRevisionView pinned_revision;
    const std::filesystem::path &work;
    const std::function<dh::Result<void>()> &checkpoint;
};

using InspectBoundEditor = Result<EditorSource> (*)(const std::filesystem::path &project,
                                                    const std::filesystem::path &root);
using MaterializeUgsApplication = Result<UgsApplicationSource> (*)(UgsApplicationQuery);
using InspectEngine = Result<EngineSource> (*)(EngineQuery);
using InspectProject = Result<ProjectSource> (*)(ProjectQuery);
} // namespace dh::source_control

namespace dh
{
using GitWorkspace = source_control::GitWorkspace;
using source_control::cleanliness_name;
} // namespace dh
