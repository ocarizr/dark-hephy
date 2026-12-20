#include "unreal_selected_package.hpp"

namespace dh::unreal_detail
{
using artifacts::json_string;
using unreal_discovery::NullRhiShaderModel;

void invoke(const fs::path &output, std::string name, const fs::path &exe,
            const std::vector<std::string> &args, const dh::UnrealProcessContext &process,
            unsigned timeout_ms)
{
    std::string receipt = "{\"cwd\":" + json_string(utf8(output)) + ",\"argv\":[" + json_string(utf8(exe));
    for (const auto &arg : args)
    {
        receipt += "," + json_string(arg);
    }

    write_evidence(output / (name + ".argv.json"), receipt + "]}\n");
    const auto status = launch(exe, args, process, output / (name + ".stdout.log"), timeout_ms);
    write_evidence(output / (name + ".exit.json"), "{\"status\":" + std::to_string(status) + "}\n");
    if (status != 0)
    {
        throw std::runtime_error(name + " failed. See " + (output / (name + ".stdout.log")).string());
    }
}

void invoke_uat(const dh::UnrealTools &tools, const fs::path &output, const std::string &name,
                std::vector<std::string> args, const dh::UnrealProcessContext &process)
{
    const auto saved = output / (name + "-saved");
    const auto logs = output / (name + "-logs");
    create_fresh_directory(saved);
    create_fresh_directory(logs);
    prefix_uat_arguments(tools, saved, logs, args);
    invoke(output, name, tools.dotnet, args, process);
}

std::string list_cook(const dh::UnrealTools &tools, const fs::path &project, const fs::path &output,
                      const std::string &name, const std::string &maps, bool dump_graph,
                      std::string_view cook_instigators, const dh::UnrealProcessContext &process)
{
    std::vector<std::string> args{utf8(project),
                                  "-run=Cook",
                                  "-CookList",
                                  std::string(cook_instigators),
                                  "-Map=" + maps,
                                  "-TargetPlatform=Windows",
                                  "-SkipEditorContent",
                                  "-NoLogTimes",
                                  "-stdout",
                                  "-unattended",
                                  "-abslog=" + utf8(output / (name + ".log"))};
    if (dump_graph)
    {
        args.emplace_back("-DumpAssetRegistry");
    }

    invoke(output, name, tools.editor, args, process);
    return read_evidence(output / (name + ".stdout.log"));
}

void verify_package_boot(const StagedGame &game, const fs::path &output, const UnrealProcessContext &process,
                         NullRhiShaderModel shader)
{
    const auto user_dir = output / "boot-user";
    create_fresh_directory(user_dir);
    std::vector<std::string> boot_args{"-nullrhi",
                                       "-nosound",
                                       "-NoSplash",
                                       "-unattended",
                                       "-stdout",
                                       "-FullStdOutLogOutput",
                                       "-abslog=" + utf8(output / "boot.game.log"),
                                       "-UserDir=" + utf8(user_dir),
                                       "-seconds=5"};
    if (shader == NullRhiShaderModel::SM5)
    {
        boot_args.emplace_back("-sm5");
    }

    if (game.project_argument)
    {
        boot_args.insert(boot_args.begin(), *game.project_argument);
    }

    invoke(output, "boot", game.executable, boot_args, process, 120000);
}
} // namespace dh::unreal_detail
