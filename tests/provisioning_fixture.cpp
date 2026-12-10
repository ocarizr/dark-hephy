#define NOMINMAX
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <windows.h>

namespace fs = std::filesystem;

namespace
{
int observe_environment(const std::filesystem::path &project)
{
    std::ofstream child(project.parent_path() / "engine-visited.txt", std::ios::binary);
    for (const auto *name : {L"DARKHEPHY_TOOL_COMPILER", L"DARKHEPHY_SDK_CONSOLE", L"DARKHEPHY_SDK_UNRELATED",
                             L"ENV07_INHERITED"})
    {
        if (const auto *value = _wgetenv(name))
        {
            const auto path = std::filesystem::path(value).generic_u8string();
            child.write(reinterpret_cast<const char *>(path.data()),
                        static_cast<std::streamsize>(path.size()));
        }

        child << '\n';
    }

    child.close();
    return child ? 0 : 1;
}
} // namespace

int wmain(int argc, wchar_t **argv)
{
    if (argc > 2 && std::wstring_view(argv[2]) == L"-run=DataValidation")
    {
        return observe_environment(argv[1]);
    }

    if (argc != 3 || std::wstring_view(argv[1]) != L"--destination")
    {
        return 2;
    }

    const fs::path target(argv[2]);
    const auto kind = target.parent_path().parent_path().parent_path();
    const auto worker = kind.parent_path().parent_path();
    // The harness owns this directory. Even a failed restriction test is isolated.
    std::ofstream outside(worker / "unexpected-write.txt");
    if (outside)
    {
        return 3;
    }

    if (fs::exists(worker / "fail-installer"))
    {
        return 3010;
    }

    fs::create_directory(target / "include");
    std::ofstream header(target / "include" / "fixture.h");
    header << "#define FIXTURE 1\n";
    header.close();
    if (fs::exists(worker / "hold-installer"))
    {
        Sleep(20'000);
    }

    if (fs::exists(worker / "gate-installer"))
    {
        const auto release = worker / "release-installer";
        constexpr auto poll_ms = 20;
        constexpr auto timeout_ms = 15'000;
        for (int elapsed = 0; !fs::exists(release); elapsed += poll_ms)
        {
            if (elapsed >= timeout_ms)
            {
                return 5;
            }

            Sleep(poll_ms);
        }
    }

    std::ofstream version(target / "version.txt");
    version << "3.2\n";
    version.close();
    return header && version ? 0 : 4;
}
