#include "unreal.hpp"
#include "paths.hpp"
#include "unreal_detail.hpp"
#include <algorithm>
#include <charconv>
#include <fstream>
#include <memory>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <spawn.h>
#include <sys/wait.h>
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
           const fs::path &log, unsigned timeout_ms)
{
    if (context.cancelled && context.cancelled())
    {
        throw std::runtime_error("Run cancelled");
    }

#ifdef _WIN32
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

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    HANDLE capture = INVALID_HANDLE_VALUE;
    if (!log.empty())
    {
        SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        capture = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &attributes, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
        if (capture == INVALID_HANDLE_VALUE)
        {
            throw std::runtime_error("Could not create process log " + log.string());
        }

        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = capture;
        startup.hStdError = capture;
        startup.hStdInput = nullptr;
    }

    const auto cwd = log.parent_path();
    PROCESS_INFORMATION process{};
    const auto started = CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, !log.empty(),
                                        environment.empty() ? 0 : CREATE_UNICODE_ENVIRONMENT,
                                        environment.empty() ? nullptr : environment.data(),
                                        log.empty() ? nullptr : cwd.c_str(), &startup, &process);
    if (capture != INVALID_HANDLE_VALUE)
    {
        CloseHandle(capture);
    }

    if (!started)
    {
        throw std::runtime_error("Could not start " + exe.string());
    }

    CloseHandle(process.hThread);
    const auto wait = WaitForSingleObject(process.hProcess, timeout_ms == 0 ? INFINITE : timeout_ms);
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
    return static_cast<int>(code);
#else
    if (!log.empty() || timeout_ms != 0)
    {
        throw std::logic_error("Captured Unreal invocation is unavailable on this host");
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
    pid_t child;
    if (posix_spawn(&child, exe.c_str(), nullptr, nullptr, argv.data(), environment) != 0)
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
    const char *runtime;
    const char *rid;
};

UnrealPlatform unreal_platform(dh::HostTarget target)
{
    switch (target)
    {
    case dh::HostTarget::Windows:
        return {"Win64", "Win64/UnrealEditor-Cmd.exe", "dotnet.exe", "win-x64"};
    case dh::HostTarget::MacOS:
        return {"Mac", "Mac/UnrealEditor-Cmd", "dotnet", "mac-arm64"};
    case dh::HostTarget::Linux:
        return {"Linux", "Linux/UnrealEditor-Cmd", "dotnet", "linux-x64"};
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

QualifyBuildTarget unreal_build_target_resolver(fs::path root, fs::path project, HostTarget host)
{
    return [root = std::move(root), project = std::move(project), host,
            discovery = std::optional<UnrealTargetDiscovery>{}](
               const build::BuildSpecification &spec, const ResolvedPackageOptions &package) mutable {
        using namespace build;
        if ((!package.scenes.empty() || package.boot || package.strict.value_or(false)) &&
            (spec.role != BuildRole::Game || spec.configuration != BuildConfiguration::Development))
        {
            throw std::invalid_argument(
                "Unreal selected-scene, boot and strict packaging require the Game Development variant");
        }

        if (!discovery)
        {
            discovery = discover_unreal_targets(root, project, host);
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

        throw std::invalid_argument("Unreal target " + std::string(status) + ": " + decision.diagnostic);
    };
}

std::vector<std::string> package_arguments(const std::string &project, const std::string &archive,
                                           HostTarget target)
{
    return {"BuildCookRun",
            "-project=" + project,
            std::string("-platform=") + unreal_platform(target).name,
            "-clientconfig=Development",
            "-build",
            "-cook",
            "-stage",
            "-pak",
            "-package",
            "-archive",
            "-archivedirectory=" + archive,
            "-unattended",
            "-nop4"};
}

int execute(const UnrealTools &tools, const ResolvedStep &step, HostTarget target, const fs::path &project,
            const fs::path &output, std::optional<artifacts::VerifiedProduct> *verified,
            const UnrealProcessContext &process)
{
    if (verified)
    {
        verified->reset();
    }

    if (step.operation == Operation::Package && step.build && step.build->target)
    {
        throw std::invalid_argument("Execution of inspected package variants is not implemented");
    }

    if (!step.package.scenes.empty() || step.package.boot || step.package.strict.value_or(false))
    {
#ifdef _WIN32
        return unreal_detail::package_selected(tools.root, target, step.package, project, output, verified,
                                               process);
#else
        throw std::invalid_argument("Unreal selected packaging requires a qualified installation and mode");
#endif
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
    auto status = launch(tools.dotnet, args, process);
    if (status == 0 && fs::is_directory(output))
    {
        for (const auto &f : fs::recursive_directory_iterator(output))
        {
            if (f.is_regular_file() && f.file_size() > 0)
            {
                return 0;
            }
        }
    }

    return 1;
}
} // namespace dh
