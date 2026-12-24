#include "adapter_internals.hpp"

#include <cstdlib>
#include <platform_contracts/paths.hpp>

namespace dh::unreal_detail
{
namespace fs = std::filesystem;

Result<void> run_tool(const fs::path &exe, const std::vector<std::string> &args, const fs::path &work,
                      const fs::path &log, const UnrealProcessContext &process)
{
    std::error_code status;
    if (fs::is_regular_file(exe, status))
    {
        auto outcome = platform::run_process({exe, args, process, log, work});
        if (outcome && *outcome.value_if() == 0)
        {
            return Result<void>::success();
        }

        if (auto *error = outcome.error_if();
            error && error->code != ErrorCode::IoFailure && error->code != ErrorCode::Unavailable)
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto filename = platform::path_to_utf8(log.filename());
    return Result<void>::failure({ErrorCode::DependencyFailure,
                                  filename
                                      ? "UGS producer command failed. See the private " + *filename.value_if()
                                      : "UGS producer command failed"});
}

Result<void> prepare_ugs_dependencies(const fs::path &root, const fs::path &work, const fs::path &log,
                                      const UnrealProcessContext &process)
{
    auto dependencies = process;
    dependencies.environment["UE_GITDEPS_ARGS"] = fs::path{};
    auto work_path = platform::path_to_utf8(work);
    if (auto *error = work_path.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::vector<std::string> dependency_args{"--root=" + *work_path.value_if()};
    if (const auto *configured = std::getenv("UE_GITDEPS"); configured && *configured)
    {
        auto cache_path = platform::path_from_utf8(configured);
        if (auto *error = cache_path.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (!cache_path.value_if()->is_absolute())
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "The operator GitDependencies cache must be an absolute path"});
        }

        std::error_code status;
        const auto cache = fs::canonical(*cache_path.value_if(), status);
        if (status || !fs::is_directory(cache, status) || artifacts::contains_path(root, cache) ||
            artifacts::contains_path(cache, root) || artifacts::contains_path(work, cache) ||
            artifacts::contains_path(cache, work))
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput,
                 "The operator GitDependencies cache must be separate from source checkouts"});
        }

        auto cache_text = platform::path_to_utf8(cache);
        if (auto *error = cache_text.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        dependency_args.emplace_back("--cache=" + *cache_text.value_if());
    }
    else
    {
        dependency_args.emplace_back("--no-cache");
    }

    return run_tool(work / "Engine/Binaries/DotNET/GitDependencies/win-x64/GitDependencies.exe",
                    dependency_args, work, log, dependencies);
}

Result<void> publish_ugs_application_tools(const fs::path &root, const fs::path &work, const fs::path &output,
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

    auto prepared = prepare_ugs_dependencies(root, work, output / "gitdependencies.log", scoped);
    if (auto *error = prepared.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto hosts = bundled_dotnet_hosts(work, HostTarget::Windows);
    if (auto *error = hosts.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (hosts.value_if()->size() != 1)
    {
        return Result<void>::failure(
            {ErrorCode::Unavailable, "UGS application requires the pinned Unreal bundled .NET SDK"});
    }

    const auto &host = hosts.value_if()->front();
    const auto dotnet_root = host.parent_path();
    std::vector<fs::path> sdks;
    std::error_code status;
    const fs::directory_iterator end;
    for (fs::directory_iterator entry(dotnet_root / "sdk", status); entry != end && !status;
         entry.increment(status))
    {
        const auto candidates = entry->path() / "Sdks";
        std::error_code observed;
        if (fs::is_regular_file(candidates / "Microsoft.NET.Sdk/Sdk/Sdk.props", observed))
        {
            sdks.push_back(candidates);
        }

        if (observed && observed != std::errc::no_such_file_or_directory)
        {
            status = observed;
            break;
        }
    }

    if (status || sdks.size() != 1)
    {
        return Result<void>::failure(
            {ErrorCode::Unavailable,
             "UGS application requires exactly one SDK in the pinned Win64 dotnet host"});
    }

    scoped.environment["DOTNET_ROOT"] = dotnet_root;
    scoped.environment["MSBuildSDKsPath"] = sdks.front();
    const auto programs = work / app_programs;
    auto published = platform::path_to_utf8(output / "published");
    if (auto *error = published.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    for (const auto *name : {"UnrealGameSyncCmd", "UnrealGameSync"})
    {
        const auto command_line = std::string_view(name) == "UnrealGameSyncCmd";
        auto project = platform::path_to_utf8(programs / name / (std::string(name) + ".csproj"));
        if (auto *error = project.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto ran = run_tool(host,
                            {"publish", *project.value_if(), "--output", *published.value_if(),
                             "--self-contained", "-c", command_line ? "Release" : "ReleaseAutoUpdate", "-r",
                             "win-x64", "-p:Version=5.9.0.0", "-p:InformationalVersion=" + version,
                             "-p:IncludeSourceRevisionInInformationalVersion=false"},
                            work, output / (std::string(name) + ".log"), scoped);
        if (auto *error = ran.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return Result<void>::success();
}
} // namespace dh::unreal_detail
