#include "adapter_internals.hpp"
#include "discovery_internals.hpp"
#include <algorithm>
#include <array>
#include <platform_contracts/bounded_metadata.hpp>
#include <platform_contracts/paths.hpp>

namespace dh::unreal_discovery
{
namespace fs = std::filesystem;
namespace metadata = unreal_target_metadata;
using namespace build;

Result<fs::path> relative_evidence_path(std::string_view value)
{
    std::string path(value);
    std::ranges::replace(path, '\\', '/');
    auto decoded = platform::path_from_utf8(path);
    if (!decoded)
    {
        return decoded;
    }

    const auto &relative = *decoded.value_if();
    if (relative.empty() || relative.has_root_path() || path.find(':') != path.npos ||
        std::ranges::find(relative, fs::path("..")) != relative.end())
    {
        return Result<fs::path>::failure({ErrorCode::InvalidInput, "Invalid engine-relative evidence path"});
    }

    return decoded;
}

namespace
{
Result<bool> stock_receipt_matches(const metadata::Fields &fields, const fs::path &root,
                                   const NativePlatform &platform, std::string_view name, BuildRole role,
                                   BuildConfiguration config, std::string_view changelist)
{
    const auto version = fields.find("Version");
    if (version == fields.end())
    {
        return Result<bool>::success(false);
    }

    auto parsed = metadata::json_fields(version->second);
    if (auto *error = parsed.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &version_fields = *parsed.value_if();
    const auto change = version_fields.find("Changelist");
    if (change == version_fields.end() || change->second != changelist)
    {
        return Result<bool>::success(false);
    }

    const auto field = [&](std::string_view key) { return metadata::json_string(fields, key).value_or(""); };
    constexpr auto engine_dir = "$(EngineDir)/"sv;
    const auto launch = field("Launch");
    const bool matches = field("TargetName") == name && metadata::role(field("TargetType")) == role &&
                         field("Platform") == platform.name &&
                         field("Architecture") == platform.architecture &&
                         metadata::configuration(field("Configuration")) == config;
    if (!matches || !launch.starts_with(engine_dir))
    {
        return Result<bool>::success(false);
    }

    auto relative = relative_evidence_path(launch.substr(engine_dir.size()));
    if (auto *error = relative.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    return unreal_detail::unreal_regular_file(root / "Engine" / *relative.value_if());
}

Result<std::optional<UnrealDiscoveredTarget>> stock_receipt(const fs::path &root,
                                                            const NativePlatform &platform,
                                                            std::string_view name, BuildRole role,
                                                            BuildConfiguration config,
                                                            std::string_view changelist)
{
    std::string stem(name);
    if (config != BuildConfiguration::Development)
    {
        auto label = configuration_label(config);
        if (auto *error = label.error_if())
        {
            return Result<std::optional<UnrealDiscoveredTarget>>::failure(std::move(*error));
        }

        stem += "-" + std::string(platform.name) + "-" + std::string(*label.value_if());
    }

    const auto receipt = root / "Engine/Binaries" / platform.name / (stem + ".target");
    auto found = unreal_detail::unreal_regular_file(receipt);
    if (auto *error = found.error_if())
    {
        return Result<std::optional<UnrealDiscoveredTarget>>::failure(std::move(*error));
    }

    if (!*found.value_if())
    {
        return Result<std::optional<UnrealDiscoveredTarget>>::success(std::nullopt);
    }

    auto text = dh::platform::read_metadata(receipt, "Unreal metadata");
    if (auto *error = text.error_if())
    {
        return Result<std::optional<UnrealDiscoveredTarget>>::failure(std::move(*error));
    }

    auto fields = metadata::json_fields(*text.value_if());
    if (auto *error = fields.error_if())
    {
        return Result<std::optional<UnrealDiscoveredTarget>>::failure(std::move(*error));
    }

    auto matched = stock_receipt_matches(*fields.value_if(), root, platform, name, role, config, changelist);
    if (auto *error = matched.error_if())
    {
        return Result<std::optional<UnrealDiscoveredTarget>>::failure(std::move(*error));
    }

    if (!*matched.value_if())
    {
        return Result<std::optional<UnrealDiscoveredTarget>>::success(std::nullopt);
    }

    return Result<std::optional<UnrealDiscoveredTarget>>::success(
        UnrealDiscoveredTarget{std::string(name), role, receipt});
}

} // namespace

StockTargets inspect_stock(const fs::path &root, const NativePlatform &platform, std::string_view changelist)
{
    StockTargets stock;
    for (const auto &[role, name] : stock_targets)
    {
        for (const auto config : configurations)
        {
            // Missing, unreadable and uninterpretable receipts cannot establish stock targets.
            auto target = stock_receipt(root, platform, name, role, config, changelist);
            if (target && *target.value_if())
            {
                stock.emplace(std::pair{role, config}, std::move(**target.value_if()));
            }
        }
    }

    return stock;
}

} // namespace dh::unreal_discovery
