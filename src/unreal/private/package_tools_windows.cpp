#include "selected_package.hpp"
#include <platform_contracts/paths.hpp>

namespace dh::unreal_detail
{
using artifacts::json_string;
using unreal_discovery::NullRhiShaderModel;

Result<void> invoke(const fs::path &output, std::string name, const fs::path &exe,
                    const std::vector<std::string> &args, const dh::UnrealProcessContext &process,
                    unsigned timeout_ms)
{
    auto cwd = platform::path_to_utf8(output);
    if (auto *error = cwd.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto tool = platform::path_to_utf8(exe);
    if (auto *error = tool.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::string receipt =
        "{\"cwd\":" + json_string(*cwd.value_if()) + ",\"argv\":[" + json_string(*tool.value_if());
    for (const auto &arg : args)
    {
        receipt += "," + json_string(arg);
    }

    auto arguments = write_evidence(output / (name + ".argv.json"), receipt + "]}\n");
    if (auto *error = arguments.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto log = output / (name + ".stdout.log");
    auto observed =
        platform::run_process({exe, args, process, log, {}, std::chrono::milliseconds(timeout_ms)});
    if (auto *error = observed.error_if();
        error && error->code != ErrorCode::Unavailable && error->code != ErrorCode::IoFailure)
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto status = observed ? *observed.value_if() : 1;
    auto recorded =
        write_evidence(output / (name + ".exit.json"), "{\"status\":" + std::to_string(status) + "}\n");
    if (auto *error = recorded.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (status != 0)
    {
        auto filename = platform::path_to_utf8(log);
        return Result<void>::failure(
            {ErrorCode::DependencyFailure,
             filename ? name + " failed. See " + *filename.value_if() : name + " failed"});
    }

    return Result<void>::success();
}

Result<void> invoke_uat(const dh::UnrealTools &tools, const fs::path &output, const std::string &name,
                        std::vector<std::string> args, const dh::UnrealProcessContext &process)
{
    const auto saved = output / (name + "-saved");
    const auto logs = output / (name + "-logs");
    auto created_saved = create_fresh_directory(saved);
    if (auto *error = created_saved.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto created_logs = create_fresh_directory(logs);
    if (auto *error = created_logs.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto prefixed = prefix_uat_arguments(tools, saved, logs, args);
    if (auto *error = prefixed.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return invoke(output, name, tools.dotnet, args, process);
}

Result<std::string> list_cook(const dh::UnrealTools &tools, const fs::path &project, const fs::path &output,
                              const std::string &name, const std::string &maps, bool dump_graph,
                              std::string_view cook_instigators, const dh::UnrealProcessContext &process)
{
    auto project_name = platform::path_to_utf8(project);
    if (auto *error = project_name.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto log_path = platform::path_to_utf8(output / (name + ".log"));
    if (auto *error = log_path.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    std::vector<std::string> args{*project_name.value_if(),
                                  "-run=Cook",
                                  "-CookList",
                                  std::string(cook_instigators),
                                  "-Map=" + maps,
                                  "-TargetPlatform=Windows",
                                  "-SkipEditorContent",
                                  "-NoLogTimes",
                                  "-stdout",
                                  "-unattended",
                                  "-abslog=" + *log_path.value_if()};
    if (dump_graph)
    {
        args.emplace_back("-DumpAssetRegistry");
    }

    auto finished = invoke(output, name, tools.editor, args, process);
    if (auto *error = finished.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return read_evidence(output / (name + ".stdout.log"));
}

Result<void> verify_package_boot(const StagedGame &game, const fs::path &output,
                                 const UnrealProcessContext &process, NullRhiShaderModel shader)
{
    const auto user_dir = output / "boot-user";
    auto opened = create_fresh_directory(user_dir);
    if (auto *error = opened.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto log_path = platform::path_to_utf8(output / "boot.game.log");
    if (auto *error = log_path.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto user_path = platform::path_to_utf8(user_dir);
    if (auto *error = user_path.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::vector<std::string> boot_args{"-nullrhi",
                                       "-nosound",
                                       "-NoSplash",
                                       "-unattended",
                                       "-stdout",
                                       "-FullStdOutLogOutput",
                                       "-abslog=" + *log_path.value_if(),
                                       "-UserDir=" + *user_path.value_if(),
                                       "-seconds=5"};
    if (shader == NullRhiShaderModel::SM5)
    {
        boot_args.emplace_back("-sm5");
    }

    if (game.project_argument)
    {
        boot_args.insert(boot_args.begin(), *game.project_argument);
    }

    return invoke(output, "boot", game.executable, boot_args, process, 120000);
}
} // namespace dh::unreal_detail
