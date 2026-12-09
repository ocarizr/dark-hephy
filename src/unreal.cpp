#include "unreal.hpp"
#include "paths.hpp"
#include "unreal_detail.hpp"
#include <algorithm>
#include <charconv>
#include <fstream>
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
int launch(const fs::path &exe, const std::vector<std::string> &args, const fs::path &log,
           unsigned timeout_ms)
{
#ifdef _WIN32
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
    const auto started = CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, !log.empty(), 0,
                                        nullptr, log.empty() ? nullptr : cwd.c_str(), &startup, &process);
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
    return code == 0 ? 0 : 1;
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
    pid_t child;
    if (posix_spawn(&child, exe.c_str(), nullptr, nullptr, argv.data(), environ) != 0)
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

    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : 1;
#endif
}

std::string utf8(const fs::path &path)
{
    auto s = path.u8string();
    return {s.begin(), s.end()};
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

UnrealTools locate(const fs::path &root, HostTarget target)
{
    const auto platform = unreal_platform(target);
    auto bin = root / "Engine/Binaries";
    UnrealTools tools{bin / platform.editor, {}, bin / "DotNET/AutomationTool/AutomationTool.dll", root};
    auto bundled = bin / "ThirdParty/DotNet";
    if (fs::is_directory(bundled))
    {
        for (auto &f : fs::recursive_directory_iterator(bundled))
        {
            if (f.path().filename() == platform.runtime &&
                f.path().parent_path().filename() == platform.rid && f.is_regular_file())
            {
                if (!tools.dotnet.empty())
                {
                    throw std::runtime_error("Ambiguous bundled .NET runtime");
                }

                tools.dotnet = f.path();
            }
        }
    }

    if (!fs::is_regular_file(tools.editor) || !fs::is_regular_file(tools.automation) || tools.dotnet.empty())
    {
        throw std::runtime_error("Incomplete Unreal installation: " + root.string());
    }

    return tools;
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
            const fs::path &output, std::optional<artifacts::VerifiedProduct> *verified)
{
    if (verified)
    {
        verified->reset();
    }

    if (!step.package.scenes.empty() || step.package.boot || step.package.strict.value_or(false))
    {
        const auto adapter = unreal_package_adapter(tools.root, target);
        const auto supports = [&](Capability capability) {
            return std::find(adapter.capabilities.begin(), adapter.capabilities.end(), capability) !=
                   adapter.capabilities.end();
        };
        if ((!step.package.scenes.empty() && !supports(Capability::PackageSceneSelection)) ||
            (step.package.boot && !supports(Capability::PackageBootScene)) ||
            (step.package.strict.value_or(false) && !supports(Capability::StrictPackage)))
        {
            throw std::invalid_argument(
                "Unreal selected packaging requires a qualified installation and mode");
        }

#ifdef _WIN32
        return unreal_detail::package_selected(tools, step.package, project, output, verified);
#else
        throw std::logic_error("Selected-scene packaging is unavailable on this host");
#endif
    }

    const auto operation = step.operation;
    if (operation == Operation::Validate)
    {
        return launch(tools.editor,
                      {utf8(project), "-run=DataValidation", "-unattended", "-nop4", "-NullRHI", "-stdout"});
    }

    if (operation == Operation::BuildEditor)
    {
        return launch(tools.dotnet, {utf8(tools.automation), "BuildTarget", "-target=Editor",
                                     "-project=" + utf8(project), "-notools", "-unattended", "-nop4"});
    }

    if (operation == Operation::Test)
    {
        fs::create_directory(output);
        auto log = output / "automation.log";
        int status = launch(tools.editor, {utf8(project), "-ExecCmds=Automation RunFilter Smoke; Quit",
                                           "-ReportExportPath=" + utf8(output), "-abslog=" + utf8(log),
                                           "-unattended", "-nop4", "-NullRHI", "-nosplash"});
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
    auto status = launch(tools.dotnet, args);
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
