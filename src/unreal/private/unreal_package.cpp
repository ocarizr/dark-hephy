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

std::optional<std::string_view> pak_mount_point(std::string_view message, dh::PakListingFormat format)
{
    constexpr std::string_view mount_marker = " with mount point \"";
    constexpr std::string_view legacy_mount = "Mount point ";
    const auto found = message.find(mount_marker);
    std::optional<std::string_view> mount_point;
    if (format == dh::PakListingFormat::LegacyMount && message.starts_with(legacy_mount))
    {
        mount_point = message.substr(legacy_mount.size());
    }
    else if (format == dh::PakListingFormat::QuotedMount && message.starts_with("Listing ") &&
             found != message.npos && message.ends_with('"'))
    {
        mount_point =
            message.substr(found + mount_marker.size(), message.size() - found - mount_marker.size() - 1);
    }

    return mount_point;
}

std::string checked_pak_mount(std::string_view point)
{
    auto mount = normalize_path(point);
    const auto relative = std::string_view(mount).substr(std::min(mount.size(), staged_mount.size()));
    if (!mount.starts_with(staged_mount) || !mount.ends_with('/') || relative.starts_with('/') ||
        relative.find("..") != relative.npos || relative.find(':') != relative.npos)
    {
        throw std::runtime_error("Unrecognized UnrealPak mount: " + mount);
    }

    return mount;
}

std::optional<size_t> pak_listing_count(std::string_view message)
{
    size_t n = 0;
    const auto parsed = std::from_chars(message.data(), message.data() + message.size(), n);
    const std::string_view suffix(parsed.ptr, message.data() + message.size());
    if (parsed.ec == std::errc{} && (suffix.starts_with(" files (") || suffix.starts_with(" file (")))
    {
        return n;
    }

    return {};
}

std::string_view pak_entry_name(std::string_view message)
{
    constexpr std::string_view offset_marker = "\" offset: ";
    const auto end = message.find(offset_marker, 1);
    if (end == message.npos)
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

    const auto entry = message.substr(1, end - 1);
    if (entry.find("<FileNamesNotLoaded>") != entry.npos)
    {
        throw std::runtime_error("UnrealPak entry name is unavailable");
    }

    return entry;
}

void record_pak_package(std::string_view entry, const std::string &mount, std::string_view project,
                        std::map<std::string, dh::PakPackage> &packages, std::set<std::string> &sidecars)
{
    auto path = normalize_path(entry);
    if (!path.starts_with(staged_mount))
    {
        path = mount + path;
    }

    path = fold_ascii_case(std::string_view(path).substr(staged_mount.size()));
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
        return;
    }

    const auto id = staged_package_id(std::string_view(path).substr(0, dot), project);

    if (sidecar)
    {
        sidecars.insert(id);
    }
    else if (!packages.emplace(id, dh::PakPackage{std::string(entry), extension == ".umap"}).second)
    {
        throw std::runtime_error("Duplicate UnrealPak package header: " + id);
    }
}

std::string_view next_listing_row(std::string_view &input)
{
    const auto end = input.find('\n');
    auto row = input.substr(0, end);
    input.remove_prefix(end == input.npos ? input.size() : end + 1);
    if (row.ends_with('\r'))
    {
        row.remove_suffix(1);
    }

    return row;
}

struct IoStoreRow
{
    std::string_view order, chunk, package_hash, package_name, filename, container;
    std::string_view offset, disk_offset, size, compressed, hash, type;
    std::string_view delivery, partition, partition_offset;
};

IoStoreRow io_store_row(std::string_view row)
{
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

    const auto &[order, chunk, package_hash, package_name, filename, container, offset, disk_offset, size,
                 compressed, hash, type, class_name, pak_chunk, platform, install, delivery, partition,
                 partition_offset] = fields;
    return {order, chunk,      package_hash, package_name, filename, container, offset,          disk_offset,
            size,  compressed, hash,         type,         delivery, partition, partition_offset};
}

bool valid_io_store_id(const IoStoreRow &row)
{
    constexpr std::array chunk_types{"Invalid",           "ExportBundleData",     "BulkData",
                                     "OptionalBulkData",  "MemoryMappedBulkData", "ScriptObjects",
                                     "ContainerHeader",   "ExternalFile",         "ShaderCodeLibrary",
                                     "ShaderCode",        "PackageStoreEntry",    "DerivedData",
                                     "EditorDerivedData", "PackageResource"};
    constexpr std::string_view hex = "0123456789abcdef";
    const auto type_id = std::ranges::find(chunk_types, row.type) - chunk_types.begin();
    return listing_hex(row.chunk, 24) && row.package_hash.starts_with("0x") && row.package_hash.size() >= 3 &&
           row.package_hash.size() <= 18 &&
           listing_hex(row.package_hash.substr(2), row.package_hash.size() - 2) &&
           row.hash.starts_with("0x") && listing_hex(row.hash.substr(2), 40) && type_id > 0 &&
           static_cast<size_t>(type_id) < chunk_types.size() &&
           row.chunk.substr(22) == std::string{"0"} + hex[static_cast<size_t>(type_id)];
}

std::uint64_t verify_io_store_chunk(const IoStoreRow &row, std::string_view container,
                                    std::span<const std::uint64_t> partitions, std::set<std::string> &chunks)
{
    const auto partition = listing_number(row.partition);
    const auto start = listing_number(row.partition_offset);
    const auto length = listing_number(row.compressed);
    if (row.container != container || listing_number(row.order) != chunks.size() || !valid_io_store_id(row) ||
        row.delivery != "Installed" || partition >= partitions.size() || start > partitions[partition] ||
        length > partitions[partition] - start || listing_number(row.disk_offset) < start ||
        !chunks.emplace(row.chunk).second)
    {
        throw std::runtime_error("Conflicting or unsupported IoStore listing row");
    }

    listing_number(row.offset);
    return length;
}

bool unnamed_io_store_chunk(const IoStoreRow &row)
{
    return row.filename.size() == row.type.size() + 2 && row.filename.starts_with('<') &&
           row.filename.ends_with('>') && row.filename.substr(1, row.type.size()) == row.type;
}

void record_io_store_export(const IoStoreRow &row, std::string_view path, std::string_view project,
                            std::map<std::string, dh::PakPackage> &packages)
{
    const auto dot = path.rfind('.');
    const auto id = staged_package_id(path.substr(staged_mount.size(), dot - staged_mount.size()), project);
    std::string raw_package_id;
    for (size_t end = 16; end > 0; end -= 2)
    {
        raw_package_id += row.chunk.substr(end - 2, 2);
    }

    const auto significant = raw_package_id.find_first_not_of('0');
    if (significant == raw_package_id.npos ||
        fold_ascii_case(row.package_hash.substr(2)) != fold_ascii_case(raw_package_id.substr(significant)) ||
        (!row.package_name.empty() && dh::package_id(row.package_name) != id) ||
        !packages.emplace(id, dh::PakPackage{std::string(row.filename), path.ends_with(".umap")}).second)
    {
        throw std::runtime_error("Conflicting IoStore package: " + id);
    }
}

bool verify_io_store_path(const IoStoreRow &row, std::string_view path, bool global, bool &has_metadata)
{
    const bool unnamed = unnamed_io_store_chunk(row);
    if (!unnamed &&
        (!path.starts_with(staged_mount) || !safe_relative_entry(path.substr(staged_mount.size()))))
    {
        throw std::runtime_error("Unsafe IoStore entry: " + std::string(row.filename));
    }

    if (row.type == "ScriptObjects" || row.type == "ContainerHeader")
    {
        if (has_metadata || (row.type == "ScriptObjects") != global || !unnamed)
        {
            throw std::runtime_error("Conflicting IoStore metadata chunk");
        }

        has_metadata = true;
    }

    const bool package = path.ends_with(".umap") || path.ends_with(".uasset");
    if (row.type != "ExportBundleData" && package)
    {
        throw std::runtime_error("IoStore package filename has an incompatible chunk type");
    }

    return package;
}

void verify_pak_listing(std::string_view mount, size_t entries, std::optional<size_t> count,
                        const std::map<std::string, dh::PakPackage> &packages,
                        const std::set<std::string> &sidecars)
{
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
        if (const auto point = pak_mount_point(message, format))
        {
            if (!mount.empty() || count)
            {
                throw std::runtime_error("Duplicate or misplaced UnrealPak mount");
            }

            mount = checked_pak_mount(*point);
            continue;
        }

        if (!message.empty() && message.front() >= '0' && message.front() <= '9')
        {
            if (const auto declared = pak_listing_count(message))
            {
                if (count)
                {
                    throw std::runtime_error("Duplicate UnrealPak file count");
                }

                count = declared;
            }

            continue;
        }

        if (!message.starts_with('"'))
        {
            continue;
        }

        if (mount.empty() || count)
        {
            throw std::runtime_error("Unrecognized UnrealPak entry");
        }

        const auto entry = pak_entry_name(message);
        ++entries;
        record_pak_package(entry, mount, project_name, packages, sidecars);
    }

    verify_pak_listing(mount, entries, count, packages, sidecars);
    return packages;
}

std::map<std::string, PakPackage> parse_io_store_listing(std::string_view csv, std::string_view project,
                                                         std::string_view container,
                                                         std::uint32_t chunk_count,
                                                         std::span<const std::uint64_t> partitions)
{
    if (chunk_count == 0 || !csv.ends_with('\n') || next_listing_row(csv) != io_store_listing_header)
    {
        throw std::runtime_error("Invalid IoStore listing header");
    }

    std::set<std::string> chunks;
    std::map<std::string, PakPackage> packages;
    const auto project_name = fold_ascii_case(project);
    const bool global = fold_ascii_case(container) == "global";
    bool has_metadata = false;
    while (!csv.empty())
    {
        const auto row = io_store_row(next_listing_row(csv));
        const auto length = verify_io_store_chunk(row, container, partitions, chunks);
        const auto data_size = listing_number(row.size);
        const auto path = fold_ascii_case(normalize_path(row.filename));
        const bool package = verify_io_store_path(row, path, global, has_metadata);
        if (row.type != "ExportBundleData")
        {
            continue;
        }

        if (global || data_size == 0 || length == 0 || !package)
        {
            throw std::runtime_error("Missing or unsupported IoStore package filename");
        }

        record_io_store_export(row, path, project_name, packages);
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
