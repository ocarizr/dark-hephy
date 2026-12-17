#include "unreal.hpp"
#include "paths.hpp"
#include "unreal_detail.hpp"
#include "unreal_target_metadata.hpp"
#include <algorithm>
#include <charconv>
#include <fstream>
#include <memory>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif
namespace fs = std::filesystem;

namespace dh::unreal_detail
{
#ifdef _WIN32
namespace
{
std::wstring environment_block(const UnrealProcessContext &context)
{
    if (context.environment.empty())
    {
        return {};
    }

    std::unique_ptr<wchar_t, decltype(&FreeEnvironmentStringsW)> inherited(GetEnvironmentStringsW(),
                                                                           &FreeEnvironmentStringsW);
    if (!inherited)
    {
        throw std::runtime_error("Could not read the process environment");
    }

    std::vector<std::wstring> entries;
    for (const auto *entry = inherited.get(); *entry;)
    {
        const std::wstring_view value(entry);
        entries.emplace_back(value);
        entry += value.size() + 1;
    }

    for (const auto &[name, path] : context.environment)
    {
        const auto prefix = from_utf8(name).wstring() + L'=';
        std::erase_if(entries, [&](const std::wstring &entry) {
            return _wcsnicmp(entry.c_str(), prefix.c_str(), prefix.size()) == 0;
        });
        entries.push_back(prefix + path.wstring());
    }

    std::ranges::sort(entries, [](const std::wstring &left, const std::wstring &right) {
        return _wcsicmp(left.c_str(), right.c_str()) < 0;
    });
    std::wstring block;
    for (const auto &entry : entries)
    {
        block += entry;
        block += L'\0';
    }

    return block;
}
} // namespace
#endif

int launch(const fs::path &exe, const std::vector<std::string> &args, const UnrealProcessContext &context,
           const fs::path &log, unsigned timeout_ms, const fs::path &working_directory,
           std::string_view windows_command_tail, ProcessOutput output, std::span<std::byte> private_response,
           bool allow_empty_response, const fs::path &private_input)
{
    if (context.cancelled && context.cancelled())
    {
        throw std::runtime_error("Run cancelled");
    }

#ifdef _WIN32
    if ((!private_response.empty() || !private_input.empty()) &&
        (output != ProcessOutput::Discard || !log.empty() || timeout_ms == 0))
    {
        throw std::invalid_argument(
            "Private process responses require a timeout and discarded diagnostic streams");
    }

    auto environment = environment_block(context);
    auto quote = [](const std::wstring &value) {
        std::wstring out = L"\"";
        size_t slashes = 0;
        for (auto c : value)
        {
            if (c == L'\\')
            {
                ++slashes;
                continue;
            }

            out.append(c == L'"' ? 2 * slashes + 1 : slashes, L'\\');
            out += c;
            slashes = 0;
        }

        return out.append(slashes * 2, L'\\') + L"\"";
    };
    std::wstring command = quote(exe.wstring());
    for (const auto &arg : args)
    {
        command += L" " + quote(dh::from_utf8(arg).wstring());
    }

    if (!windows_command_tail.empty())
    {
        command += L' ' + from_utf8(windows_command_tail).wstring();
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    const bool discard = output == ProcessOutput::Discard;
    HANDLE capture = INVALID_HANDLE_VALUE;
    HANDLE input = INVALID_HANDLE_VALUE;
    HANDLE pipe_read = nullptr;
    HANDLE pipe_write = nullptr;
    if (!log.empty() || discard)
    {
        SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        if (discard)
        {
            capture = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &attributes,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            input = CreateFileW(private_input.empty() ? L"NUL" : private_input.c_str(), GENERIC_READ,
                                private_input.empty() ? FILE_SHARE_READ | FILE_SHARE_WRITE : FILE_SHARE_READ,
                                &attributes, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (capture == INVALID_HANDLE_VALUE || input == INVALID_HANDLE_VALUE)
            {
                CloseHandle(capture);
                CloseHandle(input);
                throw std::runtime_error("Could not discard private process streams");
            }
        }
        else
        {
            capture = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &attributes, CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
            if (capture == INVALID_HANDLE_VALUE)
            {
                throw std::runtime_error("Could not create process log " + log.string());
            }
        }

        if (!private_response.empty() && (!CreatePipe(&pipe_read, &pipe_write, &attributes, 0) ||
                                          !SetHandleInformation(pipe_read, HANDLE_FLAG_INHERIT, 0)))
        {
            CloseHandle(capture);
            CloseHandle(input);
            if (pipe_read)
            {
                CloseHandle(pipe_read);
                CloseHandle(pipe_write);
            }

            throw std::runtime_error("Could not open the private process response pipe");
        }

        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = pipe_write ? pipe_write : capture;
        startup.hStdError = capture;
        startup.hStdInput = discard ? input : nullptr;
    }

    const auto cwd = working_directory.empty() ? log.parent_path() : working_directory;
    PROCESS_INFORMATION process{};
    const DWORD flags =
        (environment.empty() ? 0 : CREATE_UNICODE_ENVIRONMENT) | (discard ? CREATE_NO_WINDOW : 0);
    const auto started =
        CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, capture != INVALID_HANDLE_VALUE, flags,
                       environment.empty() ? nullptr : environment.data(),
                       cwd.empty() ? nullptr : cwd.c_str(), &startup, &process);
    if (input != INVALID_HANDLE_VALUE)
    {
        CloseHandle(input);
    }

    if (capture != INVALID_HANDLE_VALUE)
    {
        CloseHandle(capture);
    }

    if (pipe_write)
    {
        CloseHandle(pipe_write);
    }

    if (!started)
    {
        if (pipe_read)
        {
            CloseHandle(pipe_read);
        }

        throw std::runtime_error("Could not start " + exe.string());
    }

    CloseHandle(process.hThread);
    DWORD wait = WAIT_TIMEOUT;
    size_t received = 0;
    bool response_ok = true;
    if (pipe_read)
    {
        const auto start = GetTickCount64();
        do
        {
            DWORD available = 0;
            if (PeekNamedPipe(pipe_read, nullptr, 0, nullptr, &available, nullptr) && available)
            {
                DWORD count = 0;
                if (available >= private_response.size() - received ||
                    !ReadFile(pipe_read, private_response.data() + received, available, &count, nullptr) ||
                    count != available)
                {
                    response_ok = false;
                    break;
                }

                received += count;
                continue;
            }

            if (wait == WAIT_OBJECT_0)
            {
                break;
            }

            wait = WaitForSingleObject(process.hProcess, 10);
        } while (GetTickCount64() - start < timeout_ms && wait != WAIT_FAILED);
    }
    else
    {
        wait = WaitForSingleObject(process.hProcess, timeout_ms == 0 ? INFINITE : timeout_ms);
    }

    DWORD code = 1;
    if (wait == WAIT_OBJECT_0)
    {
        GetExitCodeProcess(process.hProcess, &code);
    }
    else
    {
        TerminateProcess(process.hProcess, 1);
        WaitForSingleObject(process.hProcess, INFINITE);
    }

    CloseHandle(process.hProcess);
    if (pipe_read)
    {
        if (code == 0 && (!response_ok || (received == 0 && !allow_empty_response)))
        {
            code = 1;
        }

        CloseHandle(pipe_read);
    }

    return static_cast<int>(code);
#else
    if (timeout_ms != 0 || !working_directory.empty() || !windows_command_tail.empty() ||
        !private_response.empty() || allow_empty_response || !private_input.empty())
    {
        throw std::logic_error("This Unreal invocation mode is unavailable on this host");
    }

    std::vector<std::string> strings{exe.string()};
    strings.insert(strings.end(), args.begin(), args.end());
    std::vector<char *> argv;
    for (auto &arg : strings)
    {
        argv.push_back(arg.data());
    }

    argv.push_back(nullptr);
    std::vector<std::string> overrides;
    std::vector<char *> child_environment;
    if (!context.environment.empty())
    {
        for (auto entry = environ; *entry; ++entry)
        {
            const std::string_view assignment(*entry);
            const auto name = assignment.substr(0, assignment.find('='));
            if (!context.environment.contains(name))
            {
                child_environment.push_back(*entry);
            }
        }

        for (const auto &[name, path] : context.environment)
        {
            overrides.push_back(name + '=' + path.native());
        }

        for (auto &entry : overrides)
        {
            child_environment.push_back(entry.data());
        }

        child_environment.push_back(nullptr);
    }

    auto *environment = child_environment.empty() ? environ : child_environment.data();
    posix_spawn_file_actions_t actions;
    const bool discard = output == ProcessOutput::Discard;
    const bool capture = !log.empty() || discard;
    const auto *destination = discard ? "/dev/null" : log.c_str();
    const auto flags = discard ? O_WRONLY : O_CREAT | O_EXCL | O_WRONLY;
    if (capture && posix_spawn_file_actions_init(&actions) != 0)
    {
        throw std::runtime_error("Could not initialize Unreal process log");
    }

    if (capture &&
        (posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, destination, flags, 0600) != 0 ||
         posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO) != 0 ||
         (discard &&
          posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0) != 0)))
    {
        posix_spawn_file_actions_destroy(&actions);
        throw std::runtime_error("Could not configure Unreal process log " + log.string());
    }

    pid_t child;
    const auto started =
        posix_spawn(&child, exe.c_str(), capture ? &actions : nullptr, nullptr, argv.data(), environment);
    if (capture)
    {
        posix_spawn_file_actions_destroy(&actions);
    }

    if (started != 0)
    {
        throw std::runtime_error("Could not start " + exe.string());
    }

    int status;
    while (waitpid(child, &status, 0) < 0)
    {
        if (errno != EINTR)
        {
            throw std::runtime_error("Failed waiting for engine");
        }
    }

    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
#endif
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
