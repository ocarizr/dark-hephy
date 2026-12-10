#include "dependency_inspection.hpp"
#include "paths.hpp"
#include <cstdlib>
#include <fstream>
#ifdef _WIN32
#include <windows.h>
#endif

namespace dh
{
namespace
{
bool executable_file(const std::filesystem::path &path)
{
#ifdef _WIN32
    DWORD type{};
    return (GetBinaryTypeW(std::filesystem::path(path).make_preferred().c_str(), &type) &&
            (type == SCS_32BIT_BINARY || type == SCS_64BIT_BINARY)) ||
           windows_executable(path).has_value();
#else
    using std::filesystem::perms;
    constexpr auto execute = perms::owner_exec | perms::group_exec | perms::others_exec;
    return (std::filesystem::status(path).permissions() & execute) != perms::none;
#endif
}
} // namespace

#ifdef _WIN32
std::optional<WindowsExecutable> windows_executable(const std::filesystem::path &path)
{
    std::ifstream executable(path, std::ios::binary);
    IMAGE_DOS_HEADER dos{};
    DWORD signature{};
    IMAGE_FILE_HEADER file{};
    WORD format{};
    if (!executable.read(reinterpret_cast<char *>(&dos), sizeof dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew < static_cast<LONG>(sizeof dos))
    {
        return {};
    }

    executable.seekg(dos.e_lfanew);
    if (!executable.read(reinterpret_cast<char *>(&signature), sizeof signature) ||
        !executable.read(reinterpret_cast<char *>(&file), sizeof file) ||
        !executable.read(reinterpret_cast<char *>(&format), sizeof format) ||
        signature != IMAGE_NT_SIGNATURE || !(file.Characteristics & IMAGE_FILE_EXECUTABLE_IMAGE) ||
        (file.Characteristics & IMAGE_FILE_DLL) || !file.NumberOfSections)
    {
        return {};
    }

    if (file.Machine == IMAGE_FILE_MACHINE_AMD64 && format == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
        file.SizeOfOptionalHeader >= sizeof(IMAGE_OPTIONAL_HEADER64))
    {
        return WindowsExecutable::X64;
    }

    if (file.Machine == IMAGE_FILE_MACHINE_I386 && format == IMAGE_NT_OPTIONAL_HDR32_MAGIC &&
        file.SizeOfOptionalHeader >= sizeof(IMAGE_OPTIONAL_HEADER32))
    {
        return WindowsExecutable::X86;
    }

    return {};
}
#endif

std::filesystem::path worker_dependency_root()
{
#ifdef _WIN32
    const auto *root = _wgetenv(from_utf8(dependency_root_variable).c_str());
#else
    const auto *root = std::getenv(dependency_root_variable);
#endif
    return root ? std::filesystem::path(root) : std::filesystem::path{};
}

std::filesystem::path dependency_installation(const std::filesystem::path &root,
                                              const environment::RequirementId &id)
{
    return root / environment::kind_name(id.kind) / from_utf8("id-" + id.name);
}

environment::Observation observe_custom_requirement(const std::filesystem::path &root,
                                                    const environment::RequirementId &id)
{
    using environment::ObservationState;
    if (!root.is_absolute())
    {
        return {ObservationState::undetectable,
                {},
                "Set " + std::string(dependency_root_variable) +
                    " to an absolute worker dependency directory"};
    }

    return observe_custom_installation(dependency_installation(root, id), id.kind);
}

environment::Observation observe_custom_installation(const std::filesystem::path &installation,
                                                     environment::RequirementKind kind)
{
    using environment::ObservationState;
    namespace fs = std::filesystem;
    const auto manifest = installation / "version.txt";
    try
    {
        const bool is_tool = kind == environment::RequirementKind::tool;
#if defined(_WIN32)
        constexpr auto executable = "bin/tool.exe";
#else
        constexpr auto executable = "bin/tool";
#endif
        const auto payload = installation / (is_tool ? executable : "include");
        const bool has_payload =
            is_tool ? fs::is_regular_file(payload) : fs::is_directory(payload) && !fs::is_empty(payload);
        if (!has_payload)
        {
            return {ObservationState::missing, {}, "Provide " + path_utf8(payload)};
        }

        if (is_tool)
        {
            std::ifstream file(payload, std::ios::binary);
            if (!file)
            {
                return {ObservationState::undetectable, {}, "Cannot read " + path_utf8(payload)};
            }

            if (!executable_file(payload))
            {
                return {ObservationState::undetectable, {}, "Provide an executable at " + path_utf8(payload)};
            }
        }

        constexpr std::streamsize manifest_limit = 128;
        char buffer[manifest_limit]{};
        std::ifstream stream(manifest, std::ios::binary);
        stream.read(buffer, sizeof buffer);
        if (!stream.eof() || stream.bad())
        {
            return {ObservationState::undetectable,
                    {},
                    "Provide readable numeric version metadata in " + path_utf8(manifest)};
        }

        std::string_view text(buffer, static_cast<size_t>(stream.gcount()));
        const auto last = text.find_last_not_of(" \t\r\n");
        if (last != std::string_view::npos)
        {
            text = text.substr(0, last + 1);
            text.remove_prefix(text.find_first_not_of(" \t\r\n"));
            if (const auto version = environment::parse_version(text))
            {
                return {ObservationState::present, version, "Worker metadata at " + path_utf8(manifest)};
            }
        }

        return {ObservationState::undetectable, {}, "Record one numeric version in " + path_utf8(manifest)};
    }
    catch (const fs::filesystem_error &error)
    {
        return {ObservationState::undetectable, {}, error.what()};
    }
}
} // namespace dh
