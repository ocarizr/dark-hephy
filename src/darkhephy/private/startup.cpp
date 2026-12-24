#include "entry.hpp"
#include "production/commands.hpp"
#include <cli/command_line.hpp>
#include <cstdlib>
#include <directory/provider.hpp>
#include <git/source.hpp>
#include <http/provider.hpp>
#include <iostream>
#include <perforce/source.hpp>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/legacy/paths.hpp>
#include <platform_contracts/process.hpp>
#include <result/throwing_boundary.hpp>
#include <unreal/editor_bundle.hpp>
#include <vector>

namespace
{
namespace fs = std::filesystem;

using namespace dh::source_control;

dh::Result<ProjectSource> observe_git_project(const fs::path &git, ProjectInspection inspection)
{
    if (inspection == ProjectInspection::Revision)
    {
        auto revision = git_head_revision(git);
        return dh::Result<ProjectSource>::success(
            revision ? ProjectSource{.git_revision = std::move(*revision.value_if())} : ProjectSource{});
    }

    auto configured = dh::platform::environment_value("DARKHEPHY_GIT");
    if (!configured)
    {
        return dh::Result<ProjectSource>::success();
    }

    auto executable = *configured.value_if() ? dh::platform::path_from_utf8(**configured.value_if())
                                             : dh::Result<fs::path>::success();
    if (!executable)
    {
        return dh::Result<ProjectSource>::success();
    }

    auto workspace = inspect_git_workspace(git, *executable.value_if());
    return dh::Result<ProjectSource>::success(
        ProjectSource{.git_revision = workspace.revision, .workspace = std::move(workspace)});
}

dh::Result<ProjectSource> project_source(ProjectQuery query)
{
    const auto &project = query.descriptor;
    std::error_code status;
    const bool regular = fs::is_regular_file(project, status);
    if (status && status != std::errc::no_such_file_or_directory)
    {
        return dh::Result<ProjectSource>::success();
    }

    if (!regular)
    {
        auto selected = perforce_selected(project, false);
        if (auto *error = selected.error_if())
        {
            return dh::Result<ProjectSource>::failure(std::move(*error));
        }

        ProjectSource result;
        if (*selected.value_if())
        {
            result.perforce = Snapshot{.diagnostic = "Perforce project descriptor is missing"};
        }

        return dh::Result<ProjectSource>::success(std::move(result));
    }

    auto root = git_project_root(project);
    if (!root)
    {
        return dh::Result<ProjectSource>::success();
    }

    const auto &git = *root.value_if();
    auto selected = perforce_selected(project, git.has_value());
    if (auto *error = selected.error_if())
    {
        return dh::Result<ProjectSource>::failure(std::move(*error));
    }

    if (*selected.value_if())
    {
        return dh::Result<ProjectSource>::success(
            ProjectSource{.perforce = inspect_perforce_project(project)});
    }

    const auto *binding = std::getenv("DARKHEPHY_SOURCE");
    if (!git || (binding && std::string_view(binding) == "directory"))
    {
        return dh::Result<ProjectSource>::success();
    }

    return observe_git_project(*git, query.inspection);
}

dh::Result<EngineSource> perforce_engine(EngineQuery query)
{
    auto inspected = inspect_perforce_engine(query.root, query.pinned_revision);
    if (auto *error = inspected.error_if())
    {
        return dh::Result<EngineSource>::failure(std::move(*error));
    }

    auto &imported = *inspected.value_if();
    if (!imported)
    {
        return dh::Result<EngineSource>::failure(
            {dh::ErrorCode::Unavailable, "Perforce engine evidence is unavailable"});
    }

    return dh::Result<EngineSource>::success(EngineSource{imported->revision, std::move(imported)});
}

dh::Result<EngineSource> engine_source(EngineQuery query)
{
    std::error_code status;
    const auto info = fs::symlink_status(query.root / ".git", status);
    if (status && status != std::errc::no_such_file_or_directory)
    {
        return dh::Result<EngineSource>::failure(
            {dh::ErrorCode::IoFailure, "Cannot inspect engine source metadata"});
    }

    const auto git = fs::exists(info);
    auto selected = perforce_selected(query.root, git, true);
    if (auto *error = selected.error_if())
    {
        return dh::Result<EngineSource>::failure(std::move(*error));
    }

    if (*selected.value_if())
    {
        return perforce_engine(query);
    }

    if (!git)
    {
        return dh::Result<EngineSource>::success();
    }

    auto revision = git_head_revision(query.root);
    if (!revision)
    {
        return dh::Result<EngineSource>::failure(
            {dh::ErrorCode::IoFailure, "Cannot inspect engine source metadata"});
    }

    return dh::Result<EngineSource>::success(EngineSource{std::move(*revision.value_if())});
}

dh::ugs::EditorPorts editor_ports()
{
    dh::ugs::EditorPorts ports{};
    ports.inspect = [](const fs::path &project, const fs::path &root) {
        return dh::source_control::inspect_ugs_source(project, root, dh::unreal_detail::pinned_revision());
    };
    return ports;
}

dh::ugs::ApplicationPorts application_ports()
{
    dh::ugs::ApplicationPorts ports{};
    ports.revision = dh::unreal_detail::pinned_revision();
    ports.materialize = [](dh::source_control::UgsApplicationQuery query) {
        return dh::legacy::value_or_throw(dh::source_control::materialize_ugs_application(
            query.root, query.pinned_revision, query.work, query.checkpoint));
    };
    return ports;
}

dh::production::Providers make_providers()
{
    dh::production::Providers providers{
        [](dh::UnrealTools tools) {
            tools.project_source = project_source;
            tools.engine_source = engine_source;
            return dh::UnrealOperationPorts(std::move(tools));
        },
        project_source,
        engine_source,
        editor_ports(),
        application_ports(),
        [](std::string_view depot, const fs::path &output) {
            dh::legacy::value_or_throw(dh::source_control::validate_archive_publication_grant(depot, output));
        },
        [](std::string_view path, const dh::artifacts::ZipExport &archive,
           const dh::artifacts::ArchiveVersion &version, const std::filesystem::path &scratch,
           const std::function<void()> &checkpoint) {
            return dh::legacy::value_or_throw(
                dh::source_control::publish_archive(path, archive, version, scratch, checkpoint));
        },
        [](std::filesystem::path destination,
           const dh::artifacts::ZipExport *archive) -> std::unique_ptr<dh::artifacts::PublicationProvider> {
            return std::make_unique<dh::artifacts::DirectoryProvider>(std::move(destination), archive);
        },
        [](dh::artifacts::HttpPublication settings, const dh::artifacts::ZipExport &archive,
           dh::artifacts::PublicationBearer bearer) -> std::unique_ptr<dh::artifacts::PublicationProvider> {
            return std::make_unique<dh::artifacts::HttpProvider>(std::move(settings), archive,
                                                                 std::move(bearer));
        }};
    dh::production::wire_ugs_engine(providers.editor_distribution, providers.ugs_application);
    return providers;
}

} // namespace

int dh::production::start(std::span<const std::string> arguments)
{
    constexpr dh::EngineAdapter engines[]{dh::unreal_adapter};
    return dh::cli::command_line(arguments, dh::production::commands(engines, make_providers()), std::cout,
                                 std::cerr,
                                 [] { dh::legacy::value_or_throw(dh::platform::binary_stdout()); });
}
