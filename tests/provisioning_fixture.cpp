#define NOMINMAX
#include <filesystem>
#include <fstream>
#include <windows.h>

namespace fs = std::filesystem;

int wmain(int argc, wchar_t **argv)
{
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

    std::ofstream version(target / "version.txt");
    version << "3.2\n";
    version.close();
    return header && version ? 0 : 4;
}
