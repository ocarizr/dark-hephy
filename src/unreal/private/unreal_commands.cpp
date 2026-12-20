#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "unreal_detail.hpp"
#include <stdexcept>

namespace fs = std::filesystem;

namespace dh
{
namespace unreal_detail
{
namespace
{
constexpr auto work_without_makefile = "-NoUBTMakefiles";
constexpr auto wait_for_unreal_build = "-WaitMutex";
} // namespace

std::vector<std::string> build_arguments(const UnrealTools &tools, const ResolvedBuild &build,
                                         HostTarget host, const fs::path &project, const fs::path &manifest)
{
    const auto &spec = build.specification;
    if (spec.operation != build::BuildOperation::Build ||
        build::resolve(spec.operation, {spec.role, spec.configuration, spec.platform, spec.target}, host) !=
            spec ||
        (spec.target && spec.target != build.target))
    {
        throw std::logic_error("Expected a native Unreal build specification");
    }

    if (build.target)
    {
        return {utf8(build_tool_path(tools.root)),
                *build.target,
                std::string(build_platform_name(host)),
                std::string(build::configuration_label(spec.configuration)),
                "-Project=" + utf8(project),
                work_without_makefile,
                wait_for_unreal_build,
                "-Manifest=" + utf8(manifest)};
    }

    // Preflight has always delegated selection of the project's default Editor to UAT.
    const auto ubt_args = std::string("-ubtargs=") + work_without_makefile + " " + wait_for_unreal_build +
                          " -Manifest=\"" + utf8(manifest) + "\"";
    return {utf8(tools.automation), "BuildTarget", "-target=Editor", "-project=" + utf8(project), "-notools",
            "-unattended",          "-nop4",       ubt_args};
}

engine::Invocation editor_command(const UnrealTools &tools, const engine::LowerRequest &request, bool smoke)
{
    auto args = std::vector<std::string>{utf8(request.project)};
    if (smoke)
    {
        args.insert(args.end(), {"-ExecCmds=Automation RunFilter Smoke; Quit",
                                 "-ReportExportPath=" + utf8(request.output),
                                 "-abslog=" + utf8(request.output / "automation.log"), "-unattended", "-nop4",
                                 "-NullRHI", "-nosplash"});
    }
    else
    {
        args.insert(args.end(), {"-run=DataValidation", "-unattended", "-nop4", "-NullRHI", "-stdout"});
    }

    return {tools.editor, std::move(args)};
}

void prefix_uat_arguments(const UnrealTools &tools, const fs::path &saved, const fs::path &logs,
                          std::vector<std::string> &args)
{
    args.insert(args.begin(), {utf8(tools.automation), "-WaitForUATMutex",
                               "uebp_LOCAL_ROOT=" + utf8(tools.root), "uebp_EngineSavedFolder=" + utf8(saved),
                               "uebp_LogFolder=" + utf8(logs), "uebp_FinalLogFolder=" + utf8(logs)});
}

std::vector<std::string> package_variant_arguments(const ResolvedBuild &variant, HostTarget host,
                                                   const fs::path &project, const fs::path &stage,
                                                   const fs::path &archive)
{
    using namespace build;
    const auto &spec = variant.specification;
    if (spec.operation != BuildOperation::Package ||
        resolve(spec.operation, {spec.role, spec.configuration, spec.platform, spec.target}, host) != spec ||
        (spec.target && spec.target != variant.target))
    {
        throw std::logic_error("Expected a native Unreal package specification");
    }

    const bool server = spec.role == BuildRole::Server;
    std::vector<std::string> args{"BuildCookRun",
                                  "-project=" + utf8(project),
                                  (server ? "-serverplatform=" : "-platform=") +
                                      std::string(build_platform_name(host)),
                                  (server ? "-serverconfig=" : "-clientconfig=") +
                                      std::string(build::configuration_label(spec.configuration)),
                                  "-build",
                                  "-cook",
                                  "-stage",
                                  "-pak",
                                  "-package",
                                  "-unattended",
                                  "-nop4"};
    if (variant.target)
    {
        args.emplace_back("-target=" + *variant.target);
    }

    if (server)
    {
        args.insert(args.end(), {"-server", "-noclient"});
    }
    else if (spec.role == BuildRole::Client)
    {
        args.emplace_back("-client");
    }

    if (!stage.empty())
    {
        args.emplace_back("-stagingdirectory=" + utf8(stage));
    }

    if (!archive.empty())
    {
        args.insert(args.end(), {"-archive", "-archivedirectory=" + utf8(archive)});
    }

    return args;
}

} // namespace unreal_detail

std::vector<std::string> package_arguments(const std::string &project, const std::string &archive,
                                           HostTarget target)
{
    const ResolvedBuild legacy{build::resolve(build::BuildOperation::Package, {}, target)};
    return unreal_detail::package_variant_arguments(legacy, target, from_utf8(project), {},
                                                    from_utf8(archive));
}
} // namespace dh
