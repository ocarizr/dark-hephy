#include "unreal.hpp"
#include "paths.hpp"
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

namespace
{
int launch(const fs::path &exe, const std::vector<std::string> &args)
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
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup,
                        &process))
    {
        throw std::runtime_error("Could not start " + exe.string());
    }

    CloseHandle(process.hThread);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
    return code == 0 ? 0 : 1;
#else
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

std::string utf8(const fs::path &path)
{
    auto s = path.u8string();
    return {s.begin(), s.end()};
}
} // namespace

namespace dh
{
UnrealTools locate(const fs::path &root, HostTarget target)
{
    const auto platform = unreal_platform(target);
    auto bin = root / "Engine/Binaries";
    UnrealTools tools{bin / platform.editor, {}, bin / "DotNET/AutomationTool/AutomationTool.dll"};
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
            const fs::path &output)
{
    if (step.package.strict.value_or(false))
    {
        throw std::invalid_argument("Unreal strict packaging requires a qualified inventory verifier");
    }

    if (!step.package.scenes.empty() || step.package.boot)
    {
        throw std::invalid_argument("Unreal does not support explicit package scene selection");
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
