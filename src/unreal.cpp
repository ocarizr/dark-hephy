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
#if defined(_WIN32)
constexpr auto platform = "Win64", editor = "Win64/UnrealEditor-Cmd.exe", runtime = "dotnet.exe",
               rid = "win-x64";
#elif defined(__APPLE__)
constexpr auto platform = "Mac", editor = "Mac/UnrealEditor-Cmd", runtime = "dotnet", rid = "mac-arm64";
#else
constexpr auto platform = "Linux", editor = "Linux/UnrealEditor-Cmd", runtime = "dotnet", rid = "linux-x64";
#endif
std::string utf8(const fs::path &path)
{
    auto s = path.u8string();
    return {s.begin(), s.end()};
}
} // namespace

namespace dh
{
UnrealTools locate(const fs::path &root)
{
    auto bin = root / "Engine/Binaries";
    UnrealTools tools{bin / editor, {}, bin / "DotNET/AutomationTool/AutomationTool.dll"};
    auto bundled = bin / "ThirdParty/DotNet";
    if (fs::is_directory(bundled))
    {
        for (auto &f : fs::recursive_directory_iterator(bundled))
        {
            if (f.path().filename() == runtime && f.path().parent_path().filename() == rid &&
                f.is_regular_file())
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
                                           const std::string &target)
{
    return {"BuildCookRun",
            "-project=" + project,
            "-platform=" + target,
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

int execute(const UnrealTools &tools, const std::string &step, const fs::path &project,
            const fs::path &output)
{
    if (step == "validate")
    {
        return launch(tools.editor,
                      {utf8(project), "-run=DataValidation", "-unattended", "-nop4", "-NullRHI", "-stdout"});
    }

    if (step == "build_editor")
    {
        return launch(tools.dotnet, {utf8(tools.automation), "BuildTarget", "-target=Editor",
                                     "-project=" + utf8(project), "-notools", "-unattended", "-nop4"});
    }

    if (step == "test")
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

    if (step != "package")
    {
        throw std::invalid_argument("Unsupported Unreal operation: " + step);
    }

    auto args = package_arguments(utf8(project), utf8(output), platform);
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
