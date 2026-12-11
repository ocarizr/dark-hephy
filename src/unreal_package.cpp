#include "unreal_package.hpp"
#include <algorithm>
#include <charconv>
#include <sstream>
#include <stdexcept>

namespace
{
std::string lowercase(std::string_view text)
{
    std::string result(text);
    for (auto &c : result)
    {
        if (c >= 'A' && c <= 'Z')
        {
            c = static_cast<char>(c + ('a' - 'A'));
        }
    }

    return result;
}

std::string_view pak_message(std::string_view line)
{
    constexpr std::string_view prefix = "LogPakFile: ";
    if (!line.starts_with(prefix))
    {
        return {};
    }

    line.remove_prefix(prefix.size());
    if (line.starts_with("Display: "))
    {
        line.remove_prefix(9);
    }

    return line;
}

std::string normalize_path(std::string_view text)
{
    std::string path(text);
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}
} // namespace

namespace dh
{
std::string package_id(std::string_view name)
{
    constexpr std::string_view invalid = ".\\:*?\"<>|' []&!=,+;{}()#%@";
    if (!name.starts_with('/') || name.ends_with('/') || name.find('/', 1) == name.npos ||
        name.find("//") != name.npos || name.find_first_of(invalid) != name.npos ||
        std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 32 || c >= 127; }))
    {
        throw std::runtime_error("Invalid or unsupported Unreal package ID: " + std::string(name));
    }

    return lowercase(name);
}

void require_unreal_game_map(std::string_view asset_id)
{
    if (!package_id(asset_id).starts_with("/game/"))
    {
        throw std::runtime_error("Selected Unreal scene must be a /Game map: " + std::string(asset_id));
    }
}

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

PackageGraph source_package_graph(std::istream &pages)
{
    constexpr std::string_view begin = "--- begin cacheddependsnodes ---";
    constexpr std::string_view end = "--- end cacheddependsnodes : ";
    PackageGraph graph;
    std::vector<std::string> *edges = nullptr;
    std::string line;
    bool reading = false, dependency = false;
    size_t nodes = 0;
    while (std::getline(pages, line))
    {
        if (line.ends_with('\r'))
        {
            line.pop_back();
        }

        const std::string_view text = line;
        if (!reading)
        {
            reading = text == begin;
            continue;
        }

        if (text.starts_with(end))
        {
            size_t declared = 0;
            const auto parsed =
                std::from_chars(text.data() + end.size(), text.data() + text.size(), declared);
            if (parsed.ec == std::errc{} && std::string_view(parsed.ptr) == " entries ---" &&
                declared == nodes && nodes != 0)
            {
                return graph;
            }

            break;
        }

        if (text.starts_with("\t\t\t"))
        {
            if (edges && dependency && !text.substr(3).starts_with("/script/"))
            {
                edges->emplace_back(text.substr(3));
            }
        }
        else if (text.starts_with("\t\t"))
        {
            dependency = text == "\t\thard" || text == "\t\tsoft";
        }
        else if (text.starts_with('\t'))
        {
            ++nodes;
            const auto name = text.substr(1);
            edges = nullptr;
            dependency = false;
            if (name.starts_with('/') && name.find_first_of(".:") == name.npos &&
                !name.starts_with("/script/"))
            {
                const auto [node, inserted] = graph.try_emplace(std::string(name));
                if (!inserted)
                {
                    throw std::runtime_error("Duplicate source dependency node: " + std::string(name));
                }

                edges = &node->second;
            }
        }
        else
        {
            throw std::runtime_error("Unrecognized source registry dependency row");
        }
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
    while (std::getline(stream, line))
    {
        if (line.ends_with('\r'))
        {
            line.pop_back();
        }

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
        constexpr std::string_view hard = "HardDependency: ";
        constexpr std::string_view soft = "SoftDependency: ";
        if (reason.starts_with(hard) || reason.starts_with(soft))
        {
            graph[package_id(reason.substr(reason.find(": ") + 2))].push_back(id);
        }
        else
        {
            constexpr std::string_view arrow = " -> ";
            const auto parent_end = reason.rfind(arrow);
            if (reason.starts_with('/') && parent_end != reason.npos)
            {
                const auto kind = reason.substr(parent_end + arrow.size());
                if (kind == "HardDependency" || kind == "SoftDependency")
                {
                    graph[package_id(reason.substr(0, parent_end))].push_back(id);
                }
            }
        }

        if (id.starts_with("/engine/") &&
            (reason == "StartupPackage" || reason == "StartupSoftObjectPath" ||
             reason == "StartupPackageCookLoadScope" || reason == "ServerDefaultMap -> GameDefaultObject" ||
             reason == "GameDefaultMap -> GameDefaultObject" ||
             reason == "TransitionMap -> GameDefaultObject"))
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
        if (it == reasons.end() || it->second != "CommandLinePackage")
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

bool PackageComparison::verified() const
{
    return missing.empty() && unexpected.empty();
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

std::map<std::string, PakPackage> parse_pak_listing(std::string_view log, std::string_view project,
                                                    PakListingFormat format)
{
    constexpr std::string_view path_base = "../../../";
    const auto project_name = lowercase(project);
    std::map<std::string, PakPackage> packages;
    std::set<std::string> sidecars;
    std::string mount, line;
    size_t entries = 0;
    std::optional<size_t> count;
    std::istringstream stream{std::string(log)};
    while (std::getline(stream, line))
    {
        if (line.ends_with('\r'))
        {
            line.pop_back();
        }

        const auto message = pak_message(line);
        constexpr std::string_view mount_marker = " with mount point \"";
        constexpr std::string_view legacy_mount = "Mount point ";
        const auto found = message.find(mount_marker);
        std::optional<std::string_view> mount_point;
        if (format == PakListingFormat::LegacyMount && message.starts_with(legacy_mount))
        {
            mount_point = message.substr(legacy_mount.size());
        }
        else if (format == PakListingFormat::QuotedMount && message.starts_with("Listing ") &&
                 found != message.npos && message.ends_with('"'))
        {
            mount_point =
                message.substr(found + mount_marker.size(), message.size() - found - mount_marker.size() - 1);
        }

        if (mount_point)
        {
            if (!mount.empty() || count)
            {
                throw std::runtime_error("Duplicate or misplaced UnrealPak mount");
            }

            mount = normalize_path(*mount_point);
            const auto relative = std::string_view(mount).substr(std::min(mount.size(), path_base.size()));
            if (!mount.starts_with(path_base) || !mount.ends_with('/') || relative.starts_with('/') ||
                relative.find("..") != relative.npos || relative.find(':') != relative.npos)
            {
                throw std::runtime_error("Unrecognized UnrealPak mount: " + mount);
            }

            continue;
        }

        if (!message.empty() && message.front() >= '0' && message.front() <= '9')
        {
            size_t n = 0;
            const auto parsed = std::from_chars(message.data(), message.data() + message.size(), n);
            if (parsed.ec == std::errc{} && (std::string_view(parsed.ptr).starts_with(" files (") ||
                                             std::string_view(parsed.ptr).starts_with(" file (")))
            {
                if (count)
                {
                    throw std::runtime_error("Duplicate UnrealPak file count");
                }

                count = n;
            }

            continue;
        }

        if (!message.starts_with('"'))
        {
            continue;
        }

        const auto end = message.find("\" offset:", 1);
        if (end == message.npos || mount.empty() || count)
        {
            throw std::runtime_error("Unrecognized UnrealPak entry");
        }

        ++entries;
        const auto entry = message.substr(1, end - 1);
        if (entry.find("<FileNamesNotLoaded>") != entry.npos)
        {
            throw std::runtime_error("UnrealPak entry name is unavailable");
        }

        auto path = normalize_path(entry);
        if (!path.starts_with(path_base))
        {
            path = mount + path;
        }

        path = lowercase(std::string_view(path).substr(path_base.size()));
        const auto dot = path.rfind('.');
        const auto extension = std::string_view(path).substr(dot == path.npos ? path.size() : dot);
        const bool header = extension == ".uasset" || extension == ".umap";
        const bool sidecar = extension == ".uexp" || extension == ".ubulk" || extension == ".uptnl";
        if (!header && !sidecar)
        {
            continue;
        }

        constexpr std::string_view engine_content = "engine/content/";
        const auto game_content = project_name + "/content/";
        std::string id;
        if (path.starts_with(engine_content))
        {
            id = package_id("/engine/" + path.substr(engine_content.size(), dot - engine_content.size()));
        }
        else if (path.starts_with(game_content))
        {
            id = package_id("/game/" + path.substr(game_content.size(), dot - game_content.size()));
        }
        else
        {
            throw std::runtime_error("Unrecognized UnrealPak package mount: " + std::string(entry));
        }

        if (sidecar)
        {
            sidecars.insert(id);
        }
        else if (!packages.emplace(id, PakPackage{std::string(entry), extension == ".umap"}).second)
        {
            throw std::runtime_error("Duplicate UnrealPak package header: " + id);
        }
    }

    if (mount.empty() || entries == 0 || count != entries)
    {
        throw std::runtime_error("Incomplete UnrealPak listing");
    }

    for (const auto &id : sidecars)
    {
        if (!packages.contains(id))
        {
            throw std::runtime_error("UnrealPak package sidecar has no header: " + id);
        }
    }

    return packages;
}

bool package_booted(std::string_view log, std::string_view package)
{
    const auto id = package_id(package);
    const auto object = id.substr(id.rfind('/') + 1);
    const auto marker = "logworld: bringing world " + id + "." + object + " up for play";
    const auto text = lowercase(log);
    const auto start = text.find("logworld: bringing world ");
    return start != text.npos && std::string_view(text).substr(start).starts_with(marker) &&
           (start + marker.size() == text.size() ||
            std::string_view(" (\r\n").find(text[start + marker.size()]) != std::string_view::npos);
}
} // namespace dh
