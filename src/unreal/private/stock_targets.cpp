#include "discovery_internals.hpp"
#include <algorithm>
#include <array>
#include <platform_contracts/legacy/paths.hpp>
#include <result/throwing_boundary.hpp>
#include <stdexcept>

namespace dh::unreal_discovery
{
namespace fs = std::filesystem;
namespace metadata = unreal_target_metadata;
using namespace build;

fs::path relative_evidence_path(std::string_view value)
{
    std::string path(value);
    std::ranges::replace(path, '\\', '/');
    const auto relative = from_utf8(path);
    if (relative.empty() || relative.has_root_path() || path.find(':') != path.npos ||
        std::ranges::find(relative, fs::path("..")) != relative.end())
    {
        throw std::runtime_error("Invalid engine-relative evidence path");
    }

    return relative;
}

namespace
{
std::optional<UnrealDiscoveredTarget> stock_receipt(const fs::path &root, const NativePlatform &platform,
                                                    std::string_view name, BuildRole role,
                                                    BuildConfiguration config, std::string_view changelist)
{
    const auto directory = root / "Engine/Binaries" / platform.name;
    std::string stem(name);
    if (config != BuildConfiguration::Development)
    {
        stem += "-" + std::string(platform.name) + "-" +
                std::string(dh::legacy::value_or_throw(configuration_label(config)));
    }

    const auto receipt = directory / (stem + ".target");
    if (!fs::is_regular_file(receipt))
    {
        return std::nullopt;
    }

    const auto text = metadata::read(receipt);
    const auto fields = dh::legacy::metadata_or_throw(metadata::json_fields(text));
    const auto version = fields.find("Version");
    if (version == fields.end())
    {
        return std::nullopt;
    }

    const auto version_fields = dh::legacy::metadata_or_throw(metadata::json_fields(version->second));
    if (!version_fields.contains("Changelist") || version_fields.at("Changelist") != changelist)
    {
        return std::nullopt;
    }

    const auto field = [&](std::string_view key) { return metadata::json_string(fields, key).value_or(""); };
    constexpr auto engine_dir = "$(EngineDir)/"sv;
    const auto launch = field("Launch");
    if (field("TargetName") != name || metadata::role(field("TargetType")) != role ||
        field("Platform") != platform.name || field("Architecture") != platform.architecture ||
        metadata::configuration(field("Configuration")) != config || !launch.starts_with(engine_dir) ||
        !fs::is_regular_file(root / "Engine" / relative_evidence_path(launch.substr(engine_dir.size()))))
    {
        return std::nullopt;
    }

    return UnrealDiscoveredTarget{std::string(name), role, receipt};
}

} // namespace

StockTargets inspect_stock(const fs::path &root, const NativePlatform &platform, std::string_view changelist)
{
    StockTargets stock;
    for (const auto &[role, name] : stock_targets)
    {
        for (const auto config : configurations)
        {
            try
            {
                if (auto target = stock_receipt(root, platform, name, role, config, changelist))
                {
                    stock.emplace(std::pair{role, config}, std::move(*target));
                }
            }
            catch (const std::runtime_error &)
            {
                // Missing, unreadable and uninterpretable receipts cannot establish stock targets.
            }
        }
    }

    return stock;
}

} // namespace dh::unreal_discovery
