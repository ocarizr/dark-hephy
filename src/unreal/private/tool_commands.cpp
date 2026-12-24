#include "adapter_internals.hpp"
#include <platform_contracts/paths.hpp>

namespace fs = std::filesystem;

namespace dh::unreal_detail
{
namespace
{
constexpr auto work_without_makefile = "-NoUBTMakefiles";
constexpr auto wait_for_unreal_build = "-WaitMutex";

Result<void> require_native_specification(const ResolvedBuild &build, build::BuildOperation operation,
                                          HostTarget host, std::string_view message)
{
    const auto &spec = build.specification;
    if (spec.operation != operation || (spec.target && spec.target != build.target))
    {
        return Result<void>::failure({ErrorCode::InvalidState, std::string(message)});
    }

    auto native =
        build::resolve(spec.operation, {spec.role, spec.configuration, spec.platform, spec.target}, host);
    if (auto *error = native.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*native.value_if() != spec)
    {
        return Result<void>::failure({ErrorCode::InvalidState, std::string(message)});
    }

    return Result<void>::success();
}
} // namespace

Result<std::vector<std::string>> build_arguments(const UnrealTools &tools, const ResolvedBuild &build,
                                                 HostTarget host, const fs::path &project,
                                                 const fs::path &manifest)
{
    auto native = require_native_specification(build, build::BuildOperation::Build, host,
                                               "Expected a native Unreal build specification");
    if (auto *error = native.error_if())
    {
        return Result<std::vector<std::string>>::failure(std::move(*error));
    }

    auto project_text = platform::path_to_utf8(project);
    auto manifest_text = platform::path_to_utf8(manifest);
    auto tool = platform::path_to_utf8(build.target ? build_tool_path(tools.root) : tools.automation);
    for (auto *field : {&project_text, &manifest_text, &tool})
    {
        if (auto *error = field->error_if())
        {
            return Result<std::vector<std::string>>::failure(std::move(*error));
        }
    }

    if (build.target)
    {
        auto label = build::configuration_label(build.specification.configuration);
        if (auto *error = label.error_if())
        {
            return Result<std::vector<std::string>>::failure(std::move(*error));
        }

        return Result<std::vector<std::string>>::success(std::vector<std::string>{
            *tool.value_if(), *build.target, std::string(build_platform_name(host)),
            std::string(*label.value_if()), "-Project=" + *project_text.value_if(), work_without_makefile,
            wait_for_unreal_build, "-Manifest=" + *manifest_text.value_if()});
    }

    // Preflight delegates selection of the project's default Editor to UAT.
    const auto ubt_args = std::string("-ubtargs=") + work_without_makefile + " " + wait_for_unreal_build +
                          " -Manifest=\"" + *manifest_text.value_if() + "\"";
    return Result<std::vector<std::string>>::success(std::vector<std::string>{
        *tool.value_if(), "BuildTarget", "-target=Editor", "-project=" + *project_text.value_if(), "-notools",
        "-unattended", "-nop4", ubt_args});
}

Result<engine::Invocation> editor_command(const UnrealTools &tools, const engine::LowerRequest &request,
                                          bool smoke)
{
    auto project = platform::path_to_utf8(request.project);
    if (auto *error = project.error_if())
    {
        return Result<engine::Invocation>::failure(std::move(*error));
    }

    auto args = std::vector<std::string>{std::move(*project.value_if())};
    if (smoke)
    {
        auto report = platform::path_to_utf8(request.output);
        if (auto *error = report.error_if())
        {
            return Result<engine::Invocation>::failure(std::move(*error));
        }

        auto log = platform::path_to_utf8(request.output / "automation.log");
        if (auto *error = log.error_if())
        {
            return Result<engine::Invocation>::failure(std::move(*error));
        }

        args.insert(args.end(),
                    {"-ExecCmds=Automation RunFilter Smoke; Quit", "-ReportExportPath=" + *report.value_if(),
                     "-abslog=" + *log.value_if(), "-unattended", "-nop4", "-NullRHI", "-nosplash"});
    }
    else
    {
        args.insert(args.end(), {"-run=DataValidation", "-unattended", "-nop4", "-NullRHI", "-stdout"});
    }

    return Result<engine::Invocation>::success(engine::Invocation{tools.editor, std::move(args)});
}

Result<void> prefix_uat_arguments(const UnrealTools &tools, const fs::path &saved, const fs::path &logs,
                                  std::vector<std::string> &args)
{
    auto automation = platform::path_to_utf8(tools.automation);
    auto root = platform::path_to_utf8(tools.root);
    auto saved_text = platform::path_to_utf8(saved);
    auto log = platform::path_to_utf8(logs);
    for (auto *field : {&automation, &root, &saved_text, &log})
    {
        if (auto *error = field->error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    args.insert(args.begin(),
                {*automation.value_if(), "-WaitForUATMutex", "uebp_LOCAL_ROOT=" + *root.value_if(),
                 "uebp_EngineSavedFolder=" + *saved_text.value_if(), "uebp_LogFolder=" + *log.value_if(),
                 "uebp_FinalLogFolder=" + *log.value_if()});
    return Result<void>::success();
}

Result<std::vector<std::string>> package_variant_arguments(const ResolvedBuild &variant, HostTarget host,
                                                           const fs::path &project, const fs::path &stage,
                                                           const fs::path &archive)
{
    using namespace build;
    auto native = require_native_specification(variant, BuildOperation::Package, host,
                                               "Expected a native Unreal package specification");
    if (auto *error = native.error_if())
    {
        return Result<std::vector<std::string>>::failure(std::move(*error));
    }

    const auto &spec = variant.specification;
    auto label = configuration_label(spec.configuration);
    if (auto *error = label.error_if())
    {
        return Result<std::vector<std::string>>::failure(std::move(*error));
    }

    auto project_text = platform::path_to_utf8(project);
    auto stage_text = platform::path_to_utf8(stage);
    auto archive_text = platform::path_to_utf8(archive);
    for (auto *field : {&project_text, &stage_text, &archive_text})
    {
        if (auto *error = field->error_if())
        {
            return Result<std::vector<std::string>>::failure(std::move(*error));
        }
    }

    const bool server = spec.role == BuildRole::Server;
    std::vector<std::string> args{
        "BuildCookRun",
        "-project=" + *project_text.value_if(),
        (server ? "-serverplatform=" : "-platform=") + std::string(build_platform_name(host)),
        (server ? "-serverconfig=" : "-clientconfig=") + std::string(*label.value_if()),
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
        args.emplace_back("-stagingdirectory=" + *stage_text.value_if());
    }

    if (!archive.empty())
    {
        args.insert(args.end(), {"-archive", "-archivedirectory=" + *archive_text.value_if()});
    }

    return Result<std::vector<std::string>>::success(std::move(args));
}
} // namespace dh::unreal_detail

namespace dh
{
Result<std::vector<std::string>> package_arguments(const std::string &project, const std::string &archive,
                                                   HostTarget target)
{
    auto spec = build::resolve(build::BuildOperation::Package, {}, target);
    if (auto *error = spec.error_if())
    {
        return Result<std::vector<std::string>>::failure(std::move(*error));
    }

    auto project_path = platform::path_from_utf8(project);
    auto archive_path = platform::path_from_utf8(archive);
    for (auto *field : {&project_path, &archive_path})
    {
        if (auto *error = field->error_if())
        {
            return Result<std::vector<std::string>>::failure(std::move(*error));
        }
    }

    return unreal_detail::package_variant_arguments(ResolvedBuild{*spec.value_if()}, target,
                                                    *project_path.value_if(), {}, *archive_path.value_if());
}
} // namespace dh
