#include "adapter_internals.hpp"

#include <cstdlib>
#include <platform_contracts/legacy/paths.hpp>

namespace dh::unreal_detail
{
namespace fs = std::filesystem;

void run_tool(const fs::path &exe, const std::vector<std::string> &args, const fs::path &work,
              const fs::path &log, const UnrealProcessContext &process)
{
    if (!fs::is_regular_file(exe) || launch(exe, args, process, log, 0, work) != 0)
    {
        throw std::runtime_error("UGS producer command failed. See the private " + utf8(log.filename()));
    }
}

void prepare_ugs_dependencies(const fs::path &root, const fs::path &work, const fs::path &log,
                              const UnrealProcessContext &process)
{
    auto dependencies = process;
    dependencies.environment["UE_GITDEPS_ARGS"] = fs::path{};
    std::vector<std::string> dependency_args{"--root=" + utf8(work)};
    if (const auto *configured = std::getenv("UE_GITDEPS"); configured && *configured)
    {
        const auto cache_path = from_utf8(configured);
        if (!cache_path.is_absolute())
        {
            throw std::invalid_argument("The operator GitDependencies cache must be an absolute path");
        }

        const auto cache = fs::canonical(cache_path);
        if (!fs::is_directory(cache) || artifacts::contains_path(root, cache) ||
            artifacts::contains_path(cache, root) || artifacts::contains_path(work, cache) ||
            artifacts::contains_path(cache, work))
        {
            throw std::invalid_argument(
                "The operator GitDependencies cache must be separate from source checkouts");
        }

        dependency_args.emplace_back("--cache=" + utf8(cache));
    }
    else
    {
        dependency_args.emplace_back("--no-cache");
    }

    run_tool(work / "Engine/Binaries/DotNET/GitDependencies/win-x64/GitDependencies.exe", dependency_args,
             work, log, dependencies);
}

void publish_ugs_application_tools(const fs::path &root, const fs::path &work, const fs::path &output,
                                   const std::string &version, const UnrealProcessContext &process)
{
    constexpr auto app_programs = "Engine/Source/Programs/UnrealGameSync";
    auto scoped = process;
    for (const auto *name : {"P4PASSWD", "P4TICKETS", "P4TRUST", "DARKHEPHY_P4_PUBLISH_TICKETS",
                             "DARKHEPHY_P4_PUBLISH_MIGRATION", "DARKHEPHY_PROFILE",
                             "CustomBeforeMicrosoftCommonTargets", "CustomAfterMicrosoftCommonTargets"})
    {
        scoped.environment[name] = "";
    }

    prepare_ugs_dependencies(root, work, output / "gitdependencies.log", scoped);
    const auto hosts = bundled_dotnet_hosts(work, HostTarget::Windows);
    if (hosts.size() != 1)
    {
        throw std::runtime_error("UGS application requires the pinned Unreal bundled .NET SDK");
    }

    const auto dotnet_root = hosts.front().parent_path();
    std::vector<fs::path> sdks;
    for (const auto &entry : fs::directory_iterator(dotnet_root / "sdk"))
    {
        const auto candidates = entry.path() / "Sdks";
        if (fs::is_regular_file(candidates / "Microsoft.NET.Sdk/Sdk/Sdk.props"))
        {
            sdks.push_back(candidates);
        }
    }

    if (sdks.size() != 1)
    {
        throw std::runtime_error("UGS application requires exactly one SDK in the pinned Win64 dotnet host");
    }

    scoped.environment["DOTNET_ROOT"] = dotnet_root;
    scoped.environment["MSBuildSDKsPath"] = sdks.front();
    const auto programs = work / from_utf8(app_programs);
    const auto published = output / "published";
    for (const auto *name : {"UnrealGameSyncCmd", "UnrealGameSync"})
    {
        const auto command_line = std::string_view(name) == "UnrealGameSyncCmd";
        run_tool(hosts.front(),
                 {"publish", utf8(programs / name / (std::string(name) + ".csproj")), "--output",
                  utf8(published), "--self-contained", "-c", command_line ? "Release" : "ReleaseAutoUpdate",
                  "-r", "win-x64", "-p:Version=5.9.0.0", "-p:InformationalVersion=" + version,
                  "-p:IncludeSourceRevisionInInformationalVersion=false"},
                 work, output / (std::string(name) + ".log"), scoped);
    }
}
} // namespace dh::unreal_detail
