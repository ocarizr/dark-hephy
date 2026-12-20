#include "darkhephy/unreal/unreal_package.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <sstream>
#include <stdexcept>

namespace
{
using dh::content::fold_ascii_case;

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

constexpr std::string_view staged_mount = "../../../";

bool safe_relative_entry(std::string_view path)
{
    if (path.empty() || path.ends_with('/') || path.find_first_of(":*?\"<>|") != path.npos ||
        std::ranges::any_of(path, [](unsigned char c) { return c < 32; }))
    {
        return false;
    }

    while (true)
    {
        const auto split = path.find('/');
        const auto part = path.substr(0, split);
        if (part.empty() || part.ends_with('.') || part.ends_with(' '))
        {
            return false;
        }

        if (split == path.npos)
        {
            return true;
        }

        path.remove_prefix(split + 1);
    }
}

std::string staged_package_id(std::string_view path, std::string_view project)
{
    constexpr std::string_view content = "/content/";
    const auto folder = path.find('/');
    const auto owner = path.substr(0, folder);
    if (folder != path.npos && (owner == "engine" || owner == project))
    {
        if (path.substr(folder).starts_with(content))
        {
            return dh::package_id(std::string(owner == "engine" ? "/engine/" : "/game/") +
                                  std::string(path.substr(folder + content.size())));
        }

        constexpr std::string_view plugins = "/plugins/";
        if (path.substr(folder).starts_with(plugins))
        {
            const auto start = folder + plugins.size();
            const auto index = path.find(content, start);
            if (index != path.npos)
            {
                const auto dirs = path.substr(start, index - start);
                const auto root = dirs.substr(dirs.rfind('/') + 1);
                if (!root.empty() && root != "game" && root != "engine" && root != "script")
                {
                    return dh::package_id("/" + std::string(root) + "/" +
                                          std::string(path.substr(index + content.size())));
                }
            }
        }
    }

    throw std::runtime_error("Unrecognized staged Unreal package mount: " + std::string(path));
}

std::uint64_t listing_number(std::string_view text)
{
    std::uint64_t value{};
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end)
    {
        throw std::runtime_error("Invalid IoStore listing number");
    }

    return value;
}

bool listing_hex(std::string_view text, size_t size)
{
    return text.size() == size && text.find_first_not_of("0123456789ABCDEFabcdef") == text.npos;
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

    return fold_ascii_case(name);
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

std::map<std::string, PakPackage> parse_pak_listing(std::string_view log, std::string_view project,
                                                    PakListingFormat format)
{
    constexpr auto path_base = staged_mount;
    const auto project_name = fold_ascii_case(project);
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

        constexpr std::string_view offset_marker = "\" offset: ";
        const auto end = message.find(offset_marker, 1);
        if (end == message.npos || mount.empty() || count)
        {
            throw std::runtime_error("Unrecognized UnrealPak entry");
        }

        const auto offset = message.substr(end + offset_marker.size());
        std::uint64_t position{};
        const auto parsed_offset = std::from_chars(offset.data(), offset.data() + offset.size(), position);
        if (parsed_offset.ec != std::errc{} ||
            (parsed_offset.ptr != offset.data() + offset.size() && *parsed_offset.ptr != ','))
        {
            throw std::runtime_error("Unrecognized UnrealPak entry offset");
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

        path = fold_ascii_case(std::string_view(path).substr(path_base.size()));
        if (!safe_relative_entry(path))
        {
            throw std::runtime_error("Unsafe UnrealPak entry: " + std::string(entry));
        }

        const auto dot = path.rfind('.');
        const auto extension = std::string_view(path).substr(dot == path.npos ? path.size() : dot);
        const bool header = extension == ".uasset" || extension == ".umap";
        const bool sidecar = extension == ".uexp" || extension == ".ubulk" || extension == ".uptnl";
        if (!header && !sidecar)
        {
            continue;
        }

        const auto id = staged_package_id(std::string_view(path).substr(0, dot), project_name);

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

std::map<std::string, PakPackage> parse_io_store_listing(std::string_view csv, std::string_view project,
                                                         std::string_view container,
                                                         std::uint32_t chunk_count,
                                                         std::span<const std::uint64_t> partitions)
{
    auto line = [](std::string_view &input) {
        const auto end = input.find('\n');
        auto row = input.substr(0, end);
        input.remove_prefix(end == input.npos ? input.size() : end + 1);
        if (row.ends_with('\r'))
        {
            row.remove_suffix(1);
        }

        return row;
    };
    if (chunk_count == 0 || !csv.ends_with('\n') || line(csv) != io_store_listing_header)
    {
        throw std::runtime_error("Invalid IoStore listing header");
    }

    constexpr std::array chunk_types{"Invalid",           "ExportBundleData",     "BulkData",
                                     "OptionalBulkData",  "MemoryMappedBulkData", "ScriptObjects",
                                     "ContainerHeader",   "ExternalFile",         "ShaderCodeLibrary",
                                     "ShaderCode",        "PackageStoreEntry",    "DerivedData",
                                     "EditorDerivedData", "PackageResource"};
    constexpr std::string_view hex = "0123456789abcdef";
    std::set<std::string> chunks;
    std::map<std::string, PakPackage> packages;
    const auto project_name = fold_ascii_case(project);
    const bool global = fold_ascii_case(container) == "global";
    bool has_metadata = false;
    while (!csv.empty())
    {
        auto row = line(csv);
        std::array<std::string_view, 19> fields;
        // UnrealPak writes unescaped fields with this exact delimiter.
        for (size_t i = 0; i < fields.size(); ++i)
        {
            const auto next = row.find(", ");
            if ((next == row.npos) != (i + 1 == fields.size()))
            {
                throw std::runtime_error("Malformed IoStore listing row");
            }

            fields[i] = row.substr(0, next);
            row.remove_prefix(next == row.npos ? row.size() : next + 2);
        }

        const auto &[order, chunk, package_hash, package_name, filename, name, offset, disk_offset, size,
                     compressed, hash, type, class_name, pak_chunk, platform, install, delivery, partition,
                     partition_offset] = fields;
        const auto n = listing_number(partition);
        const auto start = listing_number(partition_offset);
        const auto length = listing_number(compressed);
        const auto type_id = std::ranges::find(chunk_types, type) - chunk_types.begin();
        if (name != container || listing_number(order) != chunks.size() || !listing_hex(chunk, 24) ||
            !package_hash.starts_with("0x") || package_hash.size() < 3 || package_hash.size() > 18 ||
            !listing_hex(package_hash.substr(2), package_hash.size() - 2) || !hash.starts_with("0x") ||
            !listing_hex(hash.substr(2), 40) || type_id <= 0 ||
            static_cast<size_t>(type_id) >= chunk_types.size() ||
            chunk.substr(22) != std::string{"0"} + hex[static_cast<size_t>(type_id)] ||
            delivery != "Installed" || n >= partitions.size() || start > partitions[n] ||
            length > partitions[n] - start || listing_number(disk_offset) < start ||
            !chunks.emplace(chunk).second)
        {
            throw std::runtime_error("Conflicting or unsupported IoStore listing row");
        }

        listing_number(offset);
        const auto data_size = listing_number(size);
        const auto path = fold_ascii_case(normalize_path(filename));
        const bool unnamed = filename.size() == type.size() + 2 && filename.starts_with('<') &&
                             filename.ends_with('>') && filename.substr(1, type.size()) == type;
        if (!unnamed && (!path.starts_with(staged_mount) ||
                         !safe_relative_entry(std::string_view(path).substr(staged_mount.size()))))
        {
            throw std::runtime_error("Unsafe IoStore entry: " + std::string(filename));
        }

        if (type == "ScriptObjects" || type == "ContainerHeader")
        {
            if (has_metadata || (type == "ScriptObjects") != global || !unnamed)
            {
                throw std::runtime_error("Conflicting IoStore metadata chunk");
            }

            has_metadata = true;
        }

        const auto dot = path.rfind('.');
        const auto extension = std::string_view(path).substr(dot == path.npos ? path.size() : dot);
        const bool map = extension == ".umap";
        if (type != "ExportBundleData")
        {
            if (map || extension == ".uasset")
            {
                throw std::runtime_error("IoStore package filename has an incompatible chunk type");
            }

            continue;
        }

        if (global || data_size == 0 || length == 0 || (!map && extension != ".uasset"))
        {
            throw std::runtime_error("Missing or unsupported IoStore package filename");
        }

        const auto id = staged_package_id(
            std::string_view(path).substr(staged_mount.size(), dot - staged_mount.size()), project_name);
        std::string raw_package_id;
        for (size_t end = 16; end > 0; end -= 2)
        {
            raw_package_id += chunk.substr(end - 2, 2);
        }

        const auto significant = raw_package_id.find_first_not_of('0');
        if (significant == raw_package_id.npos ||
            fold_ascii_case(package_hash.substr(2)) != fold_ascii_case(raw_package_id.substr(significant)) ||
            (!package_name.empty() && package_id(package_name) != id) ||
            !packages.emplace(id, PakPackage{std::string(filename), map}).second)
        {
            throw std::runtime_error("Conflicting IoStore package: " + id);
        }
    }

    if (chunks.size() != chunk_count || !has_metadata)
    {
        throw std::runtime_error("Incomplete IoStore listing");
    }

    return packages;
}

bool package_booted(std::string_view log, std::string_view package)
{
    const auto id = package_id(package);
    const auto object = id.substr(id.rfind('/') + 1);
    const auto marker = "logworld: bringing world " + id + "." + object + " up for play";
    const auto text = fold_ascii_case(log);
    const auto start = text.find("logworld: bringing world ");
    return start != text.npos && std::string_view(text).substr(start).starts_with(marker) &&
           (start + marker.size() == text.size() ||
            std::string_view(" (\r\n").find(text[start + marker.size()]) != std::string_view::npos);
}
} // namespace dh
