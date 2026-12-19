#include "dependency_inspection.hpp"
#include "paths.hpp"
#include <cstdlib>
#include <darkhephy/platform_contracts/effects.hpp>
#include <darkhephy/platform_contracts/process.hpp>
#include <fstream>

namespace dh
{
namespace
{
bool executable_file(const std::filesystem::path &path)
{
    return platform::executable_file(path) || platform::windows_executable(path).has_value();
}
} // namespace

std::filesystem::path worker_dependency_root()
{
    const auto root = platform::environment_value(dependency_root_variable);
    return root ? from_utf8(*root) : std::filesystem::path{};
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
        const auto payload = installation / (is_tool ? custom_tool_executable : "include");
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
