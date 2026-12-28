#include "adapter_internals.hpp"
#include "discovery_internals.hpp"
#include "target_metadata.hpp"
#include <algorithm>
#include <platform_contracts/bounded_metadata.hpp>
#include <platform_contracts/paths.hpp>
#include <sstream>

namespace dh::unreal_target_metadata
{
namespace
{
using namespace std::string_view_literals;

constexpr auto installed_section = "[InstalledPlatforms]"sv;
constexpr auto installed_switch = "HasInstalledPlatformInfo"sv;
constexpr auto installed_array = "InstalledPlatformConfigurations"sv;

bool equal_folded(std::string_view a, std::string_view b)
{
    return std::ranges::equal(a, b, [](char x, char y) {
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; };
        return lower(x) == lower(y);
    });
}

Result<Fields> row_fields(std::string_view text)
{
    if (!text.starts_with('(') || !text.ends_with(')'))
    {
        return Result<Fields>::failure(
            {ErrorCode::InvalidInput, "Malformed InstalledPlatformConfigurations row"});
    }

    text = text.substr(1, text.size() - 2);
    Fields fields;
    while (!text.empty())
    {
        const auto assignment = text.find('=');
        if (assignment == text.npos)
        {
            return Result<Fields>::failure({ErrorCode::InvalidInput, "Malformed installed platform field"});
        }

        const auto key = trim(text.substr(0, assignment));
        text = trim(text.substr(assignment + 1));
        const auto start = text.starts_with('"') ? text.find('"', 1) : size_t{0};
        if (start == text.npos)
        {
            return Result<Fields>::failure(
                {ErrorCode::InvalidInput, "Unterminated installed platform field"});
        }

        const auto end = text.find(',', start);
        const auto field = trim(text.substr(0, end));
        if (field.empty() || (start != 0 && !field.ends_with('"')) ||
            !fields.emplace(key, unquoted(field)).second)
        {
            return Result<Fields>::failure(
                {ErrorCode::InvalidInput, "Malformed or duplicate installed platform field"});
        }

        text.remove_prefix(end == text.npos ? text.size() : end + 1);
    }

    return Result<Fields>::success(std::move(fields));
}
} // namespace

namespace
{
bool changes_installed_array(std::string_view key)
{
    return equal_folded(key, installed_array) ||
           (key.size() > 1 && equal_folded(key.substr(1), installed_array));
}

bool is_installed_row(std::string_view key)
{
    return key.size() > 1 && key.front() == '+' && equal_folded(key.substr(1), installed_array);
}

Result<std::optional<InstalledVariant>> parse_installed_variant(std::string_view value,
                                                                std::string_view platform)
{
    auto parsed = row_fields(value);
    if (auto *error = parsed.error_if())
    {
        return Result<std::optional<InstalledVariant>>::failure(std::move(*error));
    }

    const auto &fields = *parsed.value_if();
    const auto platform_name = fields.find("PlatformName");
    if (platform_name == fields.end())
    {
        return Result<std::optional<InstalledVariant>>::failure(
            {ErrorCode::InvalidInput, "Installed platform row is missing PlatformName"});
    }

    if (!equal_folded(platform_name->second, platform))
    {
        return Result<std::optional<InstalledVariant>>::success(std::nullopt);
    }

    const auto get = [&](std::string_view name, std::string_view fallback = {}) {
        const auto field = fields.find(name);
        return field == fields.end() ? fallback : field->second;
    };
    const auto type = role(get("PlatformType", "Game"));
    const auto config = configuration(get("Configuration"));
    const auto project = get("ProjectType", "Any");
    if (!type || !config || (project != "Any" && project != "Code" && project != "Content"))
    {
        return Result<std::optional<InstalledVariant>>::failure(
            {ErrorCode::InvalidInput, "Uninterpreted native installed platform variant"});
    }

    const auto project_type = project == "Code"      ? ProjectType::Code
                              : project == "Content" ? ProjectType::Content
                                                     : ProjectType::Any;
    return Result<std::optional<InstalledVariant>>::success(InstalledVariant{
        *type, *config, project_type, std::string(get("Architecture")), std::string(get("RequiredFile"))});
}
} // namespace

Result<std::vector<InstalledVariant>> installed_variants(std::string_view ini, std::string_view platform)
{
    std::vector<InstalledVariant> result;
    std::istringstream input{std::string(ini)};
    std::string line;
    bool in_section = false;
    bool enabled = false;
    bool saw_row = false;
    while (std::getline(input, line))
    {
        const auto text = trim(line);
        if (text.starts_with('['))
        {
            in_section = equal_folded(text, installed_section);
        }

        if (!in_section || text.empty() || text.starts_with(';'))
        {
            continue;
        }

        const auto equals = text.find('=');
        const auto key = trim(text.substr(0, equals));
        if (equals == text.npos)
        {
            continue;
        }

        const auto value = trim(text.substr(equals + 1));
        if (equal_folded(key, installed_switch))
        {
            enabled = equal_folded(value, "true");
        }
        else if (is_installed_row(key))
        {
            saw_row = true;
            auto variant = parse_installed_variant(value, platform);
            if (auto *error = variant.error_if())
            {
                return Result<std::vector<InstalledVariant>>::failure(std::move(*error));
            }

            if (*variant.value_if())
            {
                result.push_back(std::move(**variant.value_if()));
            }
        }
        else if (changes_installed_array(key))
        {
            return Result<std::vector<InstalledVariant>>::failure(
                {ErrorCode::InvalidInput, "Uninterpreted installed platform array operation"});
        }
    }

    if (!enabled || !saw_row)
    {
        return Result<std::vector<InstalledVariant>>::failure(
            {ErrorCode::InvalidInput, "Installed platform matrix is missing or disabled"});
    }

    return Result<std::vector<InstalledVariant>>::success(std::move(result));
}

bool has_installed_override(std::string_view ini)
{
    std::istringstream input{std::string(ini)};
    std::string line;
    while (std::getline(input, line))
    {
        if (equal_folded(trim(line), installed_section))
        {
            return true;
        }
    }

    return false;
}

} // namespace dh::unreal_target_metadata

namespace dh::unreal_discovery
{
namespace fs = std::filesystem;
namespace metadata = unreal_target_metadata;

std::string diagnostic_path(const fs::path &path)
{
    auto name = platform::path_to_utf8(path);
    return name ? std::move(*name.value_if()) : name.error_if()->message;
}

namespace
{
Result<void> check_installed_overrides(const fs::path &root, const NativePlatform &platform)
{
    const auto relative = fs::path(platform.config_directory);
    const auto filename = std::string(platform.config_directory) + "Engine.ini";
    const std::array overrides{
        root / "Engine/Config/DefaultEngine.ini",
        root / "Engine/Config" / relative / ("Base" + filename),
        root / "Engine/Config" / relative / filename,
        root / "Engine/Platforms" / relative / "Config" / ("Base" + filename),
        root / "Engine/Platforms" / relative / "Config" / filename,
    };
    for (const auto &path : overrides)
    {
        auto found = unreal_detail::unreal_regular_file(path);
        if (auto *error = found.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (!*found.value_if())
        {
            continue;
        }

        auto ini = dh::platform::read_metadata(path, "Unreal metadata");
        if (auto *error = ini.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (metadata::has_installed_override(*ini.value_if()))
        {
            return Result<void>::failure(
                {ErrorCode::Unavailable,
                 "Resolve the installed platform override in " + diagnostic_path(path)});
        }
    }

    return Result<void>::success();
}

} // namespace

Result<std::vector<metadata::InstalledVariant>> observe_installed_variants(const fs::path &root,
                                                                           const NativePlatform &platform)
{
    auto overrides = check_installed_overrides(root, platform);
    if (auto *error = overrides.error_if())
    {
        return Result<std::vector<metadata::InstalledVariant>>::failure(std::move(*error));
    }

    auto ini = dh::platform::read_metadata(root / "Engine/Config/BaseEngine.ini", "Unreal metadata");
    if (auto *error = ini.error_if())
    {
        return Result<std::vector<metadata::InstalledVariant>>::failure(std::move(*error));
    }

    return metadata::installed_variants(*ini.value_if(), platform.name);
}

} // namespace dh::unreal_discovery
