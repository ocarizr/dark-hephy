#include "unreal.hpp"
#include "paths.hpp"
#include "unreal_detail.hpp"
#include "unreal_target_metadata.hpp"
#include <algorithm>
#include <charconv>
#include <fstream>
#include <memory>
#include <stdexcept>
namespace fs = std::filesystem;

namespace dh::unreal_detail
{
int launch(const fs::path &exe, const std::vector<std::string> &args, const UnrealProcessContext &context,
           const fs::path &log, unsigned timeout_ms, const fs::path &working_directory,
           std::string_view windows_command_tail, ProcessOutput output, std::span<std::byte> private_response,
           bool allow_empty_response, const fs::path &private_input)
{
    return platform::run_process({exe, args, context, log, working_directory,
                                  std::chrono::milliseconds(timeout_ms), windows_command_tail, output,
                                  private_response, allow_empty_response, private_input});
}

std::string utf8(const fs::path &path)
{
    return dh::path_utf8(path);
}
} // namespace dh::unreal_detail

namespace
{
struct UnrealPlatform
{
    const char *name;
    const char *editor;
    const char *editor_gui;
    const char *runtime;
    const char *rid;
};

UnrealPlatform unreal_platform(dh::HostTarget target)
{
    switch (target)
    {
    case dh::HostTarget::Windows:
        return {"Win64", "Win64/UnrealEditor-Cmd.exe", "Win64/UnrealEditor.exe", "dotnet.exe", "win-x64"};
    case dh::HostTarget::MacOS:
        return {"Mac", "Mac/UnrealEditor-Cmd", "Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor", "dotnet",
                "mac-arm64"};
    case dh::HostTarget::Linux:
        return {"Linux", "Linux/UnrealEditor-Cmd", "Linux/UnrealEditor", "dotnet", "linux-x64"};
    }

    throw std::logic_error("Unknown Unreal host target");
}

} // namespace

namespace dh
{
using unreal_detail::launch;
using unreal_detail::utf8;

#ifndef _WIN32
EngineAdapter unreal_package_adapter(const fs::path &, HostTarget)
{
    return unreal_adapter;
}

void validate_unreal_package_output(const fs::path &, const fs::path &)
{
}
#endif

fs::path unreal_detail::editor_path(const fs::path &root, HostTarget host)
{
    return root / "Engine/Binaries" / unreal_platform(host).editor_gui;
}

fs::path unreal_detail::editor_command_path(const fs::path &root, HostTarget host)
{
    return root / "Engine/Binaries" / unreal_platform(host).editor;
}

fs::path unreal_detail::automation_tool_path(const fs::path &root)
{
    return root / "Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll";
}

fs::path unreal_detail::build_tool_path(const fs::path &root)
{
    return root / "Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll";
}

std::string_view unreal_detail::build_platform_name(HostTarget host)
{
    return unreal_platform(host).name;
}

std::vector<fs::path> unreal_detail::bundled_dotnet_hosts(const fs::path &root, HostTarget host)
{
    const auto platform = unreal_platform(host);
    const auto bundled = root / "Engine/Binaries/ThirdParty/DotNet";
    std::vector<fs::path> hosts;
    if (fs::is_directory(bundled))
    {
        for (const auto &file : fs::recursive_directory_iterator(bundled))
        {
            const auto directory = file.path().parent_path().filename();
            const bool legacy_windows = host == HostTarget::Windows && directory == "windows";
            if (file.path().filename() == platform.runtime && (directory == platform.rid || legacy_windows) &&
                file.is_regular_file())
            {
                hosts.push_back(file.path());
            }
        }
    }

    return hosts;
}

UnrealTools locate(const fs::path &root, HostTarget host)
{
    auto editor = unreal_detail::editor_command_path(root, host);
    auto automation = unreal_detail::automation_tool_path(root);
    auto dotnet = unreal_detail::bundled_dotnet_hosts(root, host);
    if (dotnet.size() > 1)
    {
        throw std::runtime_error("Ambiguous bundled .NET runtime");
    }

    if (!fs::is_regular_file(editor) || !fs::is_regular_file(automation) || dotnet.empty())
    {
        throw std::runtime_error("Incomplete Unreal installation: " + root.string());
    }

    return {std::move(editor), std::move(dotnet.front()), std::move(automation), root};
}

UnrealTools locate_program_tools(const fs::path &root, HostTarget host)
{
    auto dotnet = unreal_detail::bundled_dotnet_hosts(root, host);
    if (dotnet.size() != 1 || !fs::is_regular_file(unreal_detail::build_tool_path(root)))
    {
        throw std::runtime_error("Program compilation requires UnrealBuildTool and one bundled .NET host");
    }

    return {{}, std::move(dotnet.front()), {}, root};
}

namespace
{
constexpr auto package_report_filename = "package-result.json";
constexpr auto package_log_filename = "uat.stdout.log";
constexpr auto package_stage_directory = "stage";
constexpr auto package_archive_directory = "archive";
constexpr auto uat_saved_directory = "uat-saved";
constexpr auto uat_logs_directory = "uat-logs";

void validate_package_variant(const build::BuildSpecification &spec, const ResolvedPackageOptions &options)
{
    using namespace build;
    if (spec.configuration != BuildConfiguration::Development &&
        spec.configuration != BuildConfiguration::Shipping &&
        spec.configuration != BuildConfiguration::DebugGame)
    {
        throw std::invalid_argument("Unreal packaging does not support " +
                                    std::string(configuration_name(spec.configuration)) + " configuration");
    }

    if ((!options.scenes.empty() || options.boot || options.strict.value_or(false)) &&
        (spec.role != BuildRole::Game || spec.platform != TargetPlatform::Windows))
    {
        throw std::invalid_argument(
            "Unreal selected-scene, boot and strict packaging require the Game role on Win64");
    }

    if (options.container && options.scenes.empty())
    {
        throw std::invalid_argument("Unreal package container selection requires explicit scenes");
    }

    if (options.boot && spec.configuration == BuildConfiguration::Shipping)
    {
        throw std::invalid_argument(
            "Unreal Shipping boot verification is unsupported because it requires runtime logging");
    }
}

bool has_package_files(const fs::path &directory)
{
    if (fs::is_directory(directory))
    {
        for (const auto &entry : fs::recursive_directory_iterator(directory))
        {
            if (entry.is_regular_file() && entry.file_size() > 0)
            {
                return true;
            }
        }
    }

    return false;
}

fs::path named_package_receipt(const UnrealTools &tools, const ResolvedBuild &variant, HostTarget host,
                               const fs::path &project, const fs::path &stage, const fs::path &archive,
                               bool stock_target)
{
    namespace metadata = unreal_target_metadata;
    const auto &spec = variant.specification;
    const auto platform = unreal_detail::build_platform_name(host);
    auto stem = *variant.target;
    if (spec.configuration != build::BuildConfiguration::Development)
    {
        stem +=
            "-" + std::string(platform) + "-" + std::string(build::configuration_label(spec.configuration));
    }

    const auto binaries = fs::path("Binaries") / platform;
    const auto filename = stem + ".target";
    const auto project_receipt = project.parent_path() / binaries / filename;
    const auto receipt_root =
        stock_target && !fs::is_regular_file(project_receipt) ? tools.root / "Engine" : project.parent_path();
    const auto receipt = receipt_root / binaries / filename;
    if (!artifacts::contains_path(fs::canonical(receipt_root), fs::canonical(receipt)))
    {
        throw std::runtime_error("The package receipt is outside its project or engine directory");
    }

    const auto text = metadata::read(receipt);
    const auto fields = metadata::json_fields(text);
    const auto field = [&](std::string_view key) { return metadata::json_string(fields, key).value_or(""); };
    const auto identity = variant.identity(unreal_provider);
    const auto architecture = field("Architecture");
    const auto receipt_project = field("Project");
    if (field("TargetName") != *variant.target || metadata::role(field("TargetType")) != spec.role ||
        metadata::configuration(field("Configuration")) != spec.configuration ||
        field("Platform") != platform ||
        (!architecture.empty() && architecture != build::architecture_name(identity.architecture)) ||
        (receipt_project.empty()
             ? !stock_target
             : !fs::equivalent(receipt.parent_path() / from_utf8(receipt_project), project)))
    {
        throw std::runtime_error("The package receipt does not match the qualified target");
    }

    constexpr std::string_view project_dir = "$(ProjectDir)/";
    constexpr std::string_view engine_dir = "$(EngineDir)/";
    const auto launch = field("Launch");
    const auto folder = launch.starts_with(project_dir) ? project.stem() : fs::path("Engine");
    const auto marker = launch.starts_with(project_dir) ? project_dir : engine_dir;
    const auto launch_path =
        launch.starts_with(marker) ? from_utf8(launch.substr(marker.size())) : fs::path{};
    if (launch_path.empty() || launch_path.has_root_path() || launch_path != launch_path.lexically_normal() ||
        !artifacts::contains_path(binaries, launch_path))
    {
        throw std::runtime_error("The package receipt does not identify a native launch product");
    }

    const auto relative = (folder / launch_path).generic_u8string();
    const auto suffix = u8"/" + relative;
    const auto has_launch = [&](const fs::path &root) {
        const auto canonical = fs::canonical(root);
        return std::ranges::any_of(fs::recursive_directory_iterator(root), [&](const auto &entry) {
            const auto path = entry.path().lexically_relative(root).generic_u8string();
            return (path == relative || path.ends_with(suffix)) && entry.is_regular_file() &&
                   artifacts::contains_path(canonical, fs::canonical(entry.path())) && entry.file_size() != 0;
        });
    };
    if (!has_launch(stage) || !has_launch(archive))
    {
        throw std::runtime_error("The staged and archived launch products do not match the package receipt");
    }

    return receipt;
}

int package_variant(const UnrealTools &tools, const ResolvedBuild &variant,
                    const ResolvedPackageOptions &options, HostTarget host, const fs::path &project,
                    const fs::path &output, const UnrealProcessContext &process)
{
    using artifacts::json_string;
    const bool stock_target =
        variant.specification.target &&
        discover_unreal_targets(tools.root, project, host).project_kind == UnrealProjectKind::ContentOnly;
    const auto stage = output / package_stage_directory;
    const auto archive = output / package_archive_directory;
    auto args = unreal_detail::package_variant_arguments(variant, host, project, stage, archive);
    const auto saved = output / uat_saved_directory;
    const auto logs = output / uat_logs_directory;
    args.insert(args.begin(), {utf8(tools.automation), "-WaitForUATMutex",
                               "uebp_LOCAL_ROOT=" + utf8(tools.root), "uebp_EngineSavedFolder=" + utf8(saved),
                               "uebp_LogFolder=" + utf8(logs), "uebp_FinalLogFolder=" + utf8(logs)});
    validate_unreal_package_output(project, output);
    if (!fs::create_directory(output))
    {
        throw std::runtime_error("Package directory already exists: " + utf8(output));
    }

    fs::create_directory(saved);
    fs::create_directory(logs);
    std::optional<int> exit_code;
    std::string_view outcome = "error";
    fs::path receipt;
    std::string evidence_error;
    const auto report = [&] {
        std::ofstream file(output / package_report_filename, std::ios::binary);
        file.exceptions(std::ios::badbit | std::ios::failbit);
        const auto &spec = variant.specification;
        file << "{\"target\":" << json_string(*variant.target)
             << ",\"role\":" << json_string(build::role_name(spec.role))
             << ",\"configuration\":" << json_string(build::configuration_name(spec.configuration))
             << ",\"platform\":" << json_string(build::platform_name(spec.platform))
             << ",\"native_platform\":" << json_string(unreal_detail::build_platform_name(host))
             << ",\"identity\":" << artifacts::identity_json(variant.identity(unreal_provider))
             << ",\"stage\":" << json_string(package_stage_directory)
             << ",\"archive\":" << json_string(package_archive_directory)
             << ",\"outcome\":" << json_string(outcome);
        if (options.name)
        {
            file << ",\"name\":" << json_string(*options.name);
        }

        if (exit_code)
        {
            file << ",\"exit_code\":" << *exit_code;
        }

        if (!receipt.empty())
        {
            file << ",\"source_receipt\":" << json_string(utf8(receipt));
        }

        if (!evidence_error.empty())
        {
            file << ",\"reason\":" << json_string(evidence_error);
        }

        file << ",\"command\":[" << json_string(utf8(tools.dotnet));
        for (const auto &arg : args)
        {
            file << ',' << json_string(arg);
        }

        file << "]}\n";
        file.close();
    };

    bool complete = false;
    try
    {
        exit_code = unreal_detail::launch(tools.dotnet, args, process, output / package_log_filename);
        if (process.cancelled && process.cancelled())
        {
            throw std::runtime_error("Run cancelled");
        }

        if (*exit_code == 0 && variant.specification.target)
        {
            try
            {
                receipt = named_package_receipt(tools, variant, host, project, stage, archive, stock_target);
            }
            catch (const std::runtime_error &error)
            {
                evidence_error = error.what();
            }

            complete = !receipt.empty();
        }
        else
        {
            complete = *exit_code == 0 && has_package_files(stage) && has_package_files(archive);
        }

        outcome = complete ? "succeeded" : *exit_code == 0 ? "evidence_unavailable" : "failed";
    }
    catch (...)
    {
        if (process.cancelled && process.cancelled())
        {
            outcome = "cancelled";
        }

        report();
        throw;
    }

    report();
    return complete ? 0 : 1;
}
} // namespace

QualifyBuildTarget unreal_build_target_resolver(fs::path root, fs::path project, HostTarget host,
                                                bool source_setup,
                                                std::optional<UnrealEngineLifecycle> *inspected_engine,
                                                std::optional<source_control::EngineImport> verified_import)
{
    return [root = std::move(root), project = std::move(project), host, source_setup, inspected_engine,
            verified_import = std::move(verified_import), discovery = std::optional<UnrealTargetDiscovery>{}](
               const build::BuildSpecification &spec, const ResolvedPackageOptions &package) mutable {
        if (spec.operation == build::BuildOperation::Package)
        {
            validate_package_variant(spec, package);
        }

        if (!discovery)
        {
            discovery = discover_unreal_targets(root, project, host, source_setup,
                                                verified_import ? &*verified_import : nullptr);
            if (inspected_engine)
            {
                *inspected_engine = discovery->engine;
            }
        }

        const auto decision = discovery->qualify(spec);
        if (decision.eligibility == UnrealTargetEligibility::Eligible)
        {
            return decision.target.value().name;
        }

        std::string_view status = "unknown";
        if (decision.eligibility == UnrealTargetEligibility::Unsupported)
        {
            status = "unsupported";
        }
        else if (decision.eligibility == UnrealTargetEligibility::Ambiguous)
        {
            status = "ambiguous";
        }

        auto message = "Unreal target " + std::string(status) + ": " + decision.diagnostic;
        const auto &engine = discovery->engine;
        if (!source_setup && supports_unreal_source_setup(host) &&
            engine.distribution == UnrealBuildDistribution::SourceBuilt &&
            decision.eligibility == UnrealTargetEligibility::Unknown &&
            (!engine.compile_blocker.empty() || !engine.package_blocker.empty()))
        {
            message += ". A pipeline beginning with setup can prepare source tools";
        }

        throw std::invalid_argument(message);
    };
}

std::vector<std::string> unreal_detail::package_variant_arguments(const ResolvedBuild &variant,
                                                                  HostTarget host, const fs::path &project,
                                                                  const fs::path &stage,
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

std::vector<std::string> package_arguments(const std::string &project, const std::string &archive,
                                           HostTarget target)
{
    const ResolvedBuild legacy{build::resolve(build::BuildOperation::Package, {}, target)};
    return unreal_detail::package_variant_arguments(legacy, target, from_utf8(project), {},
                                                    from_utf8(archive));
}

int execute(const UnrealTools &tools, const ResolvedStep &step, HostTarget target, const fs::path &project,
            const fs::path &output, std::optional<artifacts::VerifiedProduct> *verified,
            const UnrealProcessContext &process)
{
    if (verified)
    {
        verified->reset();
    }

    if (step.operation == Operation::Package)
    {
        const ResolvedBuild legacy{build::resolve(build::BuildOperation::Package, {}, target)};
        const auto &variant = step.build ? *step.build : legacy;
        if (!variant.target && variant.specification != legacy.specification)
        {
            throw std::invalid_argument("Unreal package variant needs a qualified target");
        }

        if (step.package.name)
        {
            artifacts::validate_logical_name(*step.package.name);
        }

        if (step.package.content_policy)
        {
            require_content_policy_scenes(*step.package.content_policy, !step.package.scenes.empty());
        }

        validate_package_variant(variant.specification, step.package);
        if (!step.package.scenes.empty() || step.package.boot || step.package.strict.value_or(false))
        {
#ifdef _WIN32
            return unreal_detail::package_selected(tools.root, target, variant, step.package, project, output,
                                                   verified, process);
#else
            throw std::invalid_argument(
                "Unreal selected packaging requires a qualified installation and mode");
#endif
        }

        if (variant.target)
        {
            return package_variant(tools, variant, step.package, target, project, output, process);
        }
    }

    const auto operation = step.operation;
    if (operation == Operation::Validate)
    {
        return launch(tools.editor,
                      {utf8(project), "-run=DataValidation", "-unattended", "-nop4", "-NullRHI", "-stdout"},
                      process);
    }

    if (operation == Operation::BuildEditor || operation == Operation::Build)
    {
        return unreal_detail::compile(tools, step, target, project, output, process);
    }

    if (operation == Operation::Test)
    {
        fs::create_directory(output);
        auto log = output / "automation.log";
        int status = launch(tools.editor,
                            {utf8(project), "-ExecCmds=Automation RunFilter Smoke; Quit",
                             "-ReportExportPath=" + utf8(output), "-abslog=" + utf8(log), "-unattended",
                             "-nop4", "-NullRHI", "-nosplash"},
                            process);
        if (status != 0 || !fs::is_regular_file(output / "index.json"))
        {
            return 1;
        }

        std::ifstream evidence(log);
        constexpr std::string_view marker = "LogAutomationCommandLine: Display: Running ";
        std::string line;
        while (std::getline(evidence, line))
        {
            auto start = line.find(marker);
            if (start != std::string::npos)
            {
                unsigned count = 0;
                auto result =
                    std::from_chars(line.data() + start + marker.size(), line.data() + line.size(), count);
                if (result.ec == std::errc{} && count > 0 &&
                    std::string_view(result.ptr).starts_with(" Automation Tests"))
                {
                    return 0;
                }
            }
        }

        return 1;
    }

    if (operation != Operation::Package)
    {
        throw std::logic_error("Unknown Unreal operation");
    }

    auto args = package_arguments(utf8(project), utf8(output), target);
    args.insert(args.begin(), utf8(tools.automation));
    const auto exit_code = launch(tools.dotnet, args, process);
    const bool succeeded = exit_code == 0 && has_package_files(output);
    if (step.package.name && fs::is_directory(output))
    {
        using artifacts::json_string;
        const auto report = output / package_report_filename;
        if (fs::exists(fs::symlink_status(report)))
        {
            throw std::runtime_error("Package output collides with package-result.json");
        }

        std::ofstream file(report, std::ios::binary);
        file.exceptions(std::ios::badbit | std::ios::failbit);
        const ResolvedBuild legacy{build::resolve(build::BuildOperation::Package, {}, target)};
        file << "{\"name\":" << json_string(*step.package.name)
             << ",\"identity\":" << artifacts::identity_json(legacy.identity(unreal_provider))
             << ",\"archive\":\".\",\"outcome\":" << json_string(succeeded ? "succeeded" : "failed")
             << ",\"exit_code\":" << exit_code << "}\n";
        file.close();
    }

    return succeeded ? 0 : 1;
}
} // namespace dh
