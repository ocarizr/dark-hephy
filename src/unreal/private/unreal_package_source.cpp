#include "darkhephy/unreal/unreal_package.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace dh
{
ExpectedPackages expected_packages(const PackageGraph &graph, const PackageReasons &selected,
                                   const PackageReasons &startup)
{
    if (selected.empty())
    {
        throw std::runtime_error("No independently selected package roots");
    }

    ExpectedPackages result;
    auto add = [&](const PackageReasons &roots, bool required) {
        std::vector<std::pair<std::string, std::string>> pending(roots.begin(), roots.end());
        for (size_t i = 0; i < pending.size(); ++i)
        {
            const auto [name, reason] = pending[i];
            if (reason.empty())
            {
                throw std::runtime_error("Missing source reason for " + name);
            }

            if (!result.emplace(package_id(name), ExpectedPackage{reason, required}).second)
            {
                continue;
            }

            const auto node = graph.find(name);
            if (node == graph.end())
            {
                throw std::runtime_error("Missing source dependency evidence for " + name);
            }

            for (const auto &edge : node->second)
            {
                pending.emplace_back(edge, "Source package dependency of " + name);
            }
        }
    };

    add(selected, true);
    add(startup, false);
    return result;
}

PackageReasons selected_package_roots(const ResolvedPackageOptions &options)
{
    PackageReasons selected;
    for (const auto &scene : options.scenes)
    {
        selected.try_emplace(package_id(scene.asset_id), "Selected scene '" + scene.name + "'");
    }

    return selected;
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

    void consume(std::string_view row)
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
            begin_node(row.substr(1));
        }
        else
        {
            throw std::runtime_error("Unrecognized source registry dependency row");
        }
    }

  private:
    void begin_node(std::string_view name)
    {
        ++nodes;
        edges = nullptr;
        dependency = false;
        if (!name.starts_with('/') || name.find_first_of(".:") != name.npos || name.starts_with("/script/"))
        {
            return;
        }

        const auto [node, inserted] = graph.try_emplace(std::string(name));
        if (!inserted)
        {
            throw std::runtime_error("Duplicate source dependency node: " + std::string(name));
        }

        edges = &node->second;
    }

    std::vector<std::string> *edges = nullptr;
    bool dependency = false;
};

std::optional<std::string> cook_dependency_parent(std::string_view reason)
{
    constexpr std::string_view hard = "HardDependency: ";
    constexpr std::string_view soft = "SoftDependency: ";
    if (reason.starts_with(hard) || reason.starts_with(soft))
    {
        return package_id(reason.substr(reason.find(": ") + 2));
    }

    constexpr std::string_view arrow = " -> ";
    const auto parent_end = reason.rfind(arrow);
    if (reason.starts_with('/') && parent_end != reason.npos)
    {
        const auto kind = reason.substr(parent_end + arrow.size());
        if (kind == "HardDependency" || kind == "SoftDependency")
        {
            return package_id(reason.substr(0, parent_end));
        }
    }

    return {};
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

PackageGraph source_package_graph(std::istream &pages)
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
                return std::move(registry.graph);
            }

            break;
        }

        registry.consume(row);
    }

    throw std::runtime_error("Incomplete source Asset Registry dependency evidence");
}

ExpectedPackages cook_list_packages(std::string_view log, const PackageReasons &selected)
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
        constexpr std::string_view separator = ", Instigator: ";
        if (!line.starts_with(prefix))
        {
            success |= line.starts_with("LogInit: Display: Success - 0 error(s)");
            continue;
        }

        const std::string_view message(line.data() + prefix.size(), line.size() - prefix.size());
        const auto split = message.find(separator);
        if (split == message.npos)
        {
            throw std::runtime_error("Unrecognized source CookList evidence");
        }

        auto id = package_id(message.substr(0, split));
        const auto reason = message.substr(split + separator.size());
        if (reason.empty() || !reasons.emplace(id, reason).second)
        {
            throw std::runtime_error("Missing or duplicate CookList instigator for " + id);
        }

        graph.try_emplace(id);
        if (const auto parent = cook_dependency_parent(reason))
        {
            graph[*parent].push_back(id);
        }

        if (is_engine_startup(id, reason))
        {
            startup.emplace(id, "CookList: " + std::string(reason));
        }
    }

    if (!stream.eof() || !success)
    {
        throw std::runtime_error("Missing successful source CookList evidence");
    }

    for (const auto &[id, alias] : selected)
    {
        const auto it = reasons.find(id);
        // The cooker can record AlwaysCookMap first, even for a map passed with -Map.
        if (it == reasons.end() || (it->second != "CommandLinePackage" && it->second != "AlwaysCookMap"))
        {
            throw std::runtime_error("CookList did not recognize " + alias + " as an explicit map: " + id);
        }
    }

    auto expected = expected_packages(graph, selected, startup);
    for (auto &[id, package] : expected)
    {
        if (!package.reason.starts_with("CookList: "))
        {
            package.reason += " (CookList: " + reasons.at(id) + ")";
        }
    }

    return expected;
}

} // namespace dh
