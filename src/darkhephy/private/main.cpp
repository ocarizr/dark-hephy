#include "darkhephy/cli/command_line.hpp"
#include "darkhephy/directory/directory_provider.hpp"
#include "darkhephy/http/http_provider.hpp"
#include "production/commands.hpp"
#include <cstdlib>
#include <darkhephy/git/git_source.hpp>
#include <darkhephy/perforce/perforce_source.hpp>
#include <darkhephy/platform_contracts/effects.hpp>
#include <darkhephy/platform_contracts/paths.hpp>
#include <darkhephy/platform_contracts/process.hpp>
#include <darkhephy/unreal/unreal_ugs.hpp>
#include <iostream>
#include <vector>

namespace
{
namespace fs = std::filesystem;

dh::source_control::ProjectSource project_source(dh::source_control::ProjectQuery query)
{
    using namespace dh::source_control;
    const auto &project = query.descriptor;
    fs::path git;
    try
    {
        if (!fs::is_regular_file(project))
        {
            if (dh::source_control::perforce_selected(project, false))
            {
                return {.perforce = dh::source_control::Snapshot{
                            .diagnostic = "Perforce project descriptor is missing"}};
            }

            return {};
        }

        git = git_project_root(project);
    }
    catch (const fs::filesystem_error &)
    {
        return {};
    }

    if (dh::source_control::perforce_selected(project, !git.empty()))
    {
        return {.perforce = dh::source_control::inspect_perforce_project(project)};
    }

    if (const auto *binding = std::getenv("DARKHEPHY_SOURCE");
        binding && std::string_view(binding) == "directory")
    {
        return {};
    }

    try
    {
        if (git.empty())
        {
            return {};
        }

        if (query.inspection == ProjectInspection::Revision)
        {
            return {.git_revision = git_head_revision(git)};
        }

        const auto configured = dh::platform::environment_value("DARKHEPHY_GIT");
        auto evidence = inspect_git_workspace(git, configured ? dh::from_utf8(*configured) : fs::path{});
        return {.git_revision = evidence.revision, .workspace = std::move(evidence)};
    }
    catch (const std::runtime_error &)
    {
        return {};
    }
}

dh::source_control::EngineSource engine_source(dh::source_control::EngineQuery query)
{
    using namespace dh::source_control;
    const auto git = fs::exists(fs::symlink_status(query.root / ".git"));
    if (perforce_selected(query.root, git, true))
    {
        auto imported = inspect_perforce_engine(query.root, query.pinned_revision);
        return {imported->revision, std::move(imported)};
    }

    return {git ? git_head_revision(query.root) : std::nullopt};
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
        return dh::source_control::materialize_ugs_application(query.root, query.pinned_revision, query.work,
                                                               query.checkpoint);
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
        dh::source_control::validate_archive_publication_grant,
        dh::source_control::publish_archive,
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

int start(std::span<const std::string> arguments)
{
    constexpr dh::EngineAdapter engines[]{dh::unreal_adapter};
    return dh::cli::command_line(arguments, dh::production::commands(engines, make_providers()), std::cout,
                                 std::cerr, dh::platform::binary_stdout);
}

template <class Character> int start(int argc, Character **argv)
{
    try
    {
        std::vector<std::string> arguments;
        arguments.reserve(static_cast<size_t>(argc));
        for (int i = 0; i < argc; ++i)
        {
#ifdef _WIN32
            arguments.push_back(dh::path_utf8(argv[i]));
#else
            arguments.emplace_back(argv[i]);
#endif
        }

        return start(arguments);
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 3;
    }
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t **argv)
{
    return start(argc, argv);
}
#else
int main(int argc, char **argv)
{
    return start(argc, argv);
}
#endif
