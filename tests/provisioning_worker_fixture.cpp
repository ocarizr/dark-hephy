#include "../src/artifacts.hpp"
#include "../src/provisioning.hpp"
#include <iostream>
#include <memory>
#include <windows.h>

namespace
{
int worker_error(const char *operation)
{
    const auto error = GetLastError();
    std::cerr << operation << " (Windows error " << error << ")\n";
    return 1;
}

HANDLE inherit_stream(DWORD stream)
{
    const auto process = GetCurrentProcess();
    HANDLE copy{};
    if (!DuplicateHandle(process, GetStdHandle(stream), process, &copy, 0, TRUE, DUPLICATE_SAME_ACCESS))
    {
        return nullptr;
    }

    return copy;
}

int run_standard_worker_tests(const wchar_t *python)
{
    HANDLE raw_token{};
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_DUPLICATE | TOKEN_QUERY | TOKEN_ASSIGN_PRIMARY,
                          &raw_token))
    {
        return worker_error("Could not open the test runner token");
    }

    const std::unique_ptr<void, decltype(&CloseHandle)> current(raw_token, CloseHandle);
    HANDLE raw_standard{};
    if (!CreateRestrictedToken(current.get(), LUA_TOKEN, 0, nullptr, 0, nullptr, 0, nullptr, &raw_standard))
    {
        return worker_error("Could not create a standard test runner token");
    }

    const std::unique_ptr<void, decltype(&CloseHandle)> standard(raw_standard, CloseHandle);
    TOKEN_ELEVATION elevation{};
    DWORD size{};
    if (!GetTokenInformation(standard.get(), TokenElevation, &elevation, sizeof elevation, &size))
    {
        return worker_error("Could not inspect the restricted test runner token");
    }

    if (elevation.TokenIsElevated != 0)
    {
        std::cerr << "The restricted test runner token is still elevated\n";
        return 1;
    }

    std::wstring command = L"\"" + std::wstring(python) + L"\" -m pytest python";
    const std::unique_ptr<void, decltype(&CloseHandle)> output(inherit_stream(STD_OUTPUT_HANDLE),
                                                               CloseHandle);
    const std::unique_ptr<void, decltype(&CloseHandle)> error(inherit_stream(STD_ERROR_HANDLE), CloseHandle);
    SECURITY_ATTRIBUTES attributes{sizeof attributes, nullptr, TRUE};
    const auto raw_input =
        CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ, &attributes, OPEN_EXISTING, 0, nullptr);
    const std::unique_ptr<void, decltype(&CloseHandle)> input(
        raw_input == INVALID_HANDLE_VALUE ? nullptr : raw_input, CloseHandle);
    if (!output || !error || !input)
    {
        return worker_error("Could not inherit the test runner streams");
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    startup.hStdInput = input.get();
    startup.hStdOutput = output.get();
    startup.hStdError = error.get();
    PROCESS_INFORMATION child{};
    if (!CreateProcessAsUserW(standard.get(), python, command.data(), nullptr, nullptr, TRUE,
                              CREATE_NEW_CONSOLE, nullptr, nullptr, &startup, &child))
    {
        return worker_error("Could not start pytest as a standard worker");
    }

    const std::unique_ptr<void, decltype(&CloseHandle)> process(child.hProcess, CloseHandle);
    CloseHandle(child.hThread);
    DWORD exit_code{};
    if (WaitForSingleObject(process.get(), INFINITE) != WAIT_OBJECT_0 ||
        !GetExitCodeProcess(process.get(), &exit_code))
    {
        return worker_error("Could not obtain the standard worker test result");
    }

    if (exit_code != 0)
    {
        std::cerr << "Standard worker pytest exited with status " << exit_code << '\n';
    }

    return static_cast<int>(exit_code);
}
} // namespace

int wmain(int argc, wchar_t **argv)
{
    namespace dhp = dh::provisioning;
    namespace fs = std::filesystem;
    if (argc >= 2 && std::wstring_view(argv[1]) == L"--pytest-as-standard")
    {
        if (argc != 3)
        {
            std::cerr << "Usage: provisioning_worker_fixture --pytest-as-standard PYTHON_EXE\n";
            return 1;
        }

        return run_standard_worker_tests(argv[2]);
    }

    if (argc != 4 || std::wstring_view(argv[1]) != L"--prepare-worker")
    {
        return 1;
    }

    const dh::environment::RequirementId sdk{dh::environment::RequirementKind::sdk, "fixture"};
    constexpr dh::environment::Version version{3, 2};
    const fs::path root(argv[2]);
    const fs::path payload(argv[3]);
    const dhp::Grants grants{
        {sdk, {version, dhp::UnattendedInstaller{payload, dh::artifacts::measure(payload).sha256}}}};
    const auto action = dhp::preview(sdk, dh::environment::VersionConstraint::exact(version), root, grants);
    if (const auto *prepared = std::get_if<dhp::Action>(&action))
    {
        dhp::prepare(*prepared, root, grants);
        return 0;
    }

    return 2;
}
