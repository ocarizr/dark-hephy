#include <algorithm>
#include <array>
#include <charconv>
#include <sstream>
#include <stdexcept>
#include <unreal/package_evidence.hpp>
#include <utility>

namespace dh
{
Result<std::string> package_id(std::string_view name)
{
    constexpr std::string_view invalid = ".\\:*?\"<>|' []&!=,+;{}()#%@";
    if (!name.starts_with('/') || name.ends_with('/') || name.find('/', 1) == name.npos ||
        name.find("//") != name.npos || name.find_first_of(invalid) != name.npos ||
        std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 32 || c >= 127; }))
    {
        return Result<std::string>::failure(
            {ErrorCode::DependencyFailure, "Invalid or unsupported Unreal package ID: " + std::string(name)});
    }

    return Result<std::string>::success(content::fold_ascii_case(name));
}

Result<ExpectedPackages> expected_packages(const PackageGraph &graph, const PackageReasons &selected,
                                           const PackageReasons &startup)
{
    if (selected.empty())
    {
        return Result<ExpectedPackages>::failure(
            {ErrorCode::DependencyFailure, "No independently selected package roots"});
    }

    ExpectedPackages result;
    auto add = [&](const PackageReasons &roots, bool required) -> Result<void> {
        std::vector<std::pair<std::string, std::string>> pending(roots.begin(), roots.end());
        for (size_t i = 0; i < pending.size(); ++i)
        {
            const auto [name, reason] = pending[i];
            if (reason.empty())
            {
                return Result<void>::failure(
                    {ErrorCode::DependencyFailure, "Missing source reason for " + name});
            }

            auto id = package_id(name);
            if (auto *error = id.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            if (!result.emplace(std::move(*id.value_if()), ExpectedPackage{reason, required}).second)
            {
                continue;
            }

            const auto node = graph.find(name);
            if (node == graph.end())
            {
                return Result<void>::failure(
                    {ErrorCode::DependencyFailure, "Missing source dependency evidence for " + name});
            }

            for (const auto &edge : node->second)
            {
                pending.emplace_back(edge, "Source package dependency of " + name);
            }
        }

        return Result<void>::success();
    };

    auto selected_roots = add(selected, true);
    if (auto *error = selected_roots.error_if())
    {
        return Result<ExpectedPackages>::failure(std::move(*error));
    }

    auto startup_roots = add(startup, false);
    if (auto *error = startup_roots.error_if())
    {
        return Result<ExpectedPackages>::failure(std::move(*error));
    }

    return Result<ExpectedPackages>::success(std::move(result));
}

Result<PackageReasons> selected_package_roots(const ResolvedPackageOptions &options)
{
    PackageReasons selected;
    for (const auto &scene : options.scenes)
    {
        auto id = package_id(scene.asset_id);
        if (auto *error = id.error_if())
        {
            return Result<PackageReasons>::failure(std::move(*error));
        }

        selected.try_emplace(std::move(*id.value_if()), "Selected scene '" + scene.name + "'");
    }

    return Result<PackageReasons>::success(std::move(selected));
}

namespace
{
bool registry_count_matches(std::string_view count, size_t nodes)
{
    size_t declared = 0;
    const auto parsed = std::from_chars(count.data(), count.data() + count.size(), declared);
    return parsed.ec == std::errc{} &&
           std::string_view(parsed.ptr, count.data() + count.size()) == " entries ---" && declared == nodes &&
           nodes != 0;
}

bool next_evidence_line(std::istream &pages, std::string &line)
{
    if (!std::getline(pages, line))
    {
        return false;
    }

    if (line.ends_with('\r'))
    {
        line.pop_back();
    }

    return true;
}

struct RegistryRows
{
    PackageGraph graph;
    size_t nodes = 0;

    Result<void> consume(std::string_view row)
    {
        if (row.starts_with("\t\t\t"))
        {
            if (edges && dependency && !row.substr(3).starts_with("/script/"))
            {
                edges->emplace_back(row.substr(3));
            }
        }
        else if (row.starts_with("\t\t"))
        {
            dependency = row == "\t\thard" || row == "\t\tsoft";
        }
        else if (row.starts_with('\t'))
        {
            return begin_node(row.substr(1));
        }
        else
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure, "Unrecognized source registry dependency row"});
        }

        return Result<void>::success();
    }

  private:
    Result<void> begin_node(std::string_view name)
    {
        ++nodes;
        edges = nullptr;
        dependency = false;
        if (!name.starts_with('/') || name.find_first_of(".:") != name.npos || name.starts_with("/script/"))
        {
            return Result<void>::success();
        }

        const auto [node, inserted] = graph.try_emplace(std::string(name));
        if (!inserted)
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure, "Duplicate source dependency node: " + std::string(name)});
        }

        edges = &node->second;
        return Result<void>::success();
    }

    std::vector<std::string> *edges = nullptr;
    bool dependency = false;
};

Result<std::optional<std::string>> cook_dependency_parent(std::string_view reason)
{
    constexpr std::string_view hard = "HardDependency: ";
    constexpr std::string_view soft = "SoftDependency: ";
    if (reason.starts_with(hard) || reason.starts_with(soft))
    {
        auto parent = package_id(reason.substr(reason.find(": ") + 2));
        if (auto *error = parent.error_if())
        {
            return Result<std::optional<std::string>>::failure(std::move(*error));
        }

        return Result<std::optional<std::string>>::success(std::move(*parent.value_if()));
    }

    constexpr std::string_view arrow = " -> ";
    const auto parent_end = reason.rfind(arrow);
    if (reason.starts_with('/') && parent_end != reason.npos)
    {
        const auto kind = reason.substr(parent_end + arrow.size());
        if (kind == "HardDependency" || kind == "SoftDependency")
        {
            auto parent = package_id(reason.substr(0, parent_end));
            if (auto *error = parent.error_if())
            {
                return Result<std::optional<std::string>>::failure(std::move(*error));
            }

            return Result<std::optional<std::string>>::success(std::move(*parent.value_if()));
        }
    }

    return Result<std::optional<std::string>>::success(std::nullopt);
}

bool is_engine_startup(std::string_view id, std::string_view reason)
{
    constexpr std::array<std::string_view, 6> startup_reasons{"StartupPackage",
                                                              "StartupSoftObjectPath",
                                                              "StartupPackageCookLoadScope",
                                                              "ServerDefaultMap -> GameDefaultObject",
                                                              "GameDefaultMap -> GameDefaultObject",
                                                              "TransitionMap -> GameDefaultObject"};
    return id.starts_with("/engine/") && std::ranges::find(startup_reasons, reason) != startup_reasons.end();
}
} // namespace

Result<PackageGraph> source_package_graph(std::istream &pages)
{
    constexpr std::string_view begin = "--- begin cacheddependsnodes ---";
    constexpr std::string_view end = "--- end cacheddependsnodes : ";
    RegistryRows registry;
    std::string line;
    bool reading = false;
    while (next_evidence_line(pages, line))
    {
        const std::string_view row = line;
        if (!reading)
        {
            reading = row == begin;
            continue;
        }

        if (row.starts_with(end))
        {
            if (registry_count_matches(row.substr(end.size()), registry.nodes))
            {
                return Result<PackageGraph>::success(std::move(registry.graph));
            }

            break;
        }

        auto observed = registry.consume(row);
        if (auto *error = observed.error_if())
        {
            return Result<PackageGraph>::failure(std::move(*error));
        }
    }

    return Result<PackageGraph>::failure(
        {ErrorCode::DependencyFailure, "Incomplete source Asset Registry dependency evidence"});
}

namespace
{
Result<void> record_cook_instigator(std::string_view message, PackageGraph &graph, PackageReasons &startup,
                                    std::map<std::string, std::string> &reasons)
{
    constexpr std::string_view separator = ", Instigator: ";
    const auto split = message.find(separator);
    if (split == message.npos)
    {
        return Result<void>::failure({ErrorCode::DependencyFailure, "Unrecognized source CookList evidence"});
    }

    auto normalized = package_id(message.substr(0, split));
    if (auto *error = normalized.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto &id = *normalized.value_if();
    const auto reason = message.substr(split + separator.size());
    if (reason.empty() || !reasons.emplace(id, reason).second)
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "Missing or duplicate CookList instigator for " + id});
    }

    graph.try_emplace(id);
    auto parent = cook_dependency_parent(reason);
    if (auto *error = parent.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*parent.value_if())
    {
        graph[**parent.value_if()].push_back(id);
    }

    if (is_engine_startup(id, reason))
    {
        startup.emplace(id, "CookList: " + std::string(reason));
    }

    return Result<void>::success();
}
} // namespace

Result<ExpectedPackages> cook_list_packages(std::string_view log, const PackageReasons &selected)
{
    PackageGraph graph;
    PackageReasons startup;
    std::map<std::string, std::string> reasons;
    std::istringstream stream{std::string(log)};
    bool success = false;
    std::string line;
    while (next_evidence_line(stream, line))
    {
        constexpr std::string_view prefix = "LogCookList: Display: ";
        if (!line.starts_with(prefix))
        {
            success |= line.starts_with("LogInit: Display: Success - 0 error(s)");
            continue;
        }

        const std::string_view message(line.data() + prefix.size(), line.size() - prefix.size());
        auto recorded = record_cook_instigator(message, graph, startup, reasons);
        if (auto *error = recorded.error_if())
        {
            return Result<ExpectedPackages>::failure(std::move(*error));
        }
    }

    if (!stream.eof() || !success)
    {
        return Result<ExpectedPackages>::failure(
            {ErrorCode::DependencyFailure, "Missing successful source CookList evidence"});
    }

    for (const auto &[id, alias] : selected)
    {
        const auto it = reasons.find(id);
        // The cooker can record AlwaysCookMap first, even for a map passed with -Map.
        if (it == reasons.end() || (it->second != "CommandLinePackage" && it->second != "AlwaysCookMap"))
        {
            return Result<ExpectedPackages>::failure(
                {ErrorCode::DependencyFailure,
                 "CookList did not recognize " + alias + " as an explicit map: " + id});
        }
    }

    auto expected = expected_packages(graph, selected, startup);
    if (!expected)
    {
        return expected;
    }

    for (auto &[id, package] : *expected.value_if())
    {
        if (!package.reason.starts_with("CookList: "))
        {
            const auto reason = reasons.find(id);
            if (reason == reasons.end())
            {
                return Result<ExpectedPackages>::failure(
                    {ErrorCode::DependencyFailure, "Missing CookList instigator for " + id});
            }

            package.reason += " (CookList: " + reason->second + ")";
        }
    }

    return expected;
}

bool is_unlisted_map(std::string_view id, const PakPackage &package, const PackageReasons &selected)
{
    // Unreal includes this startup package independently of project scene selection.
    constexpr std::string_view engine_startup_map = "/engine/maps/entry";
    return package.map && id != engine_startup_map && !selected.contains(id);
}

std::vector<content::Finding> unreal_content_findings(const content::Policy &policy, std::string_view id,
                                                      bool unlisted_map)
{
    // Reviewed against the Engine/Content directories in both UE 5.9.0 distributions.
    static constexpr content::EditorRule catalog[]{
        {"/engine/basicshapes/", "Engine basic shapes and materials used for grayboxing"},
        {"/engine/editor/", "Engine editor resources"},
        {"/engine/editorblueprintresources/", "Blueprint editor resources"},
        {"/engine/editorkismetresources/", "Kismet editor resources"},
        {"/engine/editorlandscaperesources/", "Landscape editor resources"},
        {"/engine/editormaterials/", "Engine editor materials"},
        {"/engine/editormeshes/", "Engine editor and preview meshes"},
        {"/engine/editorresources/", "Engine editor icons and resources"},
        {"/engine/editorshapes/", "Engine editor shapes"},
        {"/engine/editorshellmaterials/", "Engine editor shell materials"},
        {"/engine/editorsounds/", "Engine editor sounds"},
    };
    auto findings = content::detect(policy, id, catalog);
    if (unlisted_map && policy.unlisted_maps != content::Severity::Ignore)
    {
        findings.push_back({content::FindingKind::UnlistedMaps, policy.unlisted_maps, id,
                            "Shipped map is outside the package scene selection"});
    }

    return findings;
}

Result<void> require_unreal_game_map(std::string_view asset_id)
{
    auto id = package_id(asset_id);
    if (auto *error = id.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!id.value_if()->starts_with("/game/"))
    {
        return Result<void>::failure({ErrorCode::DependencyFailure,
                                      "Selected Unreal scene must be a /Game map: " + std::string(asset_id)});
    }

    return Result<void>::success();
}

bool PackageComparison::verified(const std::set<std::string> &explained_unexpected) const
{
    return missing.empty() && unexpected == explained_unexpected;
}

PackageComparison compare_packages(const ExpectedPackages &expected, const std::set<std::string> &observed)
{
    PackageComparison result;
    for (const auto &[name, evidence] : expected)
    {
        if (evidence.required && !observed.contains(name))
        {
            result.missing.insert(name);
        }
    }

    for (const auto &name : observed)
    {
        if (!expected.contains(name))
        {
            result.unexpected.insert(name);
        }
    }

    return result;
}

Result<bool> package_booted(std::string_view log, std::string_view package)
{
    auto normalized = package_id(package);
    if (auto *error = normalized.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &id = *normalized.value_if();
    const auto object = id.substr(id.rfind('/') + 1);
    const auto marker = "logworld: bringing world " + id + "." + object + " up for play";
    const auto text = content::fold_ascii_case(log);
    const auto start = text.find("logworld: bringing world ");
    return Result<bool>::success(
        start != text.npos && std::string_view(text).substr(start).starts_with(marker) &&
        (start + marker.size() == text.size() ||
         std::string_view(" (\r\n").find(text[start + marker.size()]) != std::string_view::npos));
}

} // namespace dh
