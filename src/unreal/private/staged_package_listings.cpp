#include "staged_package_paths.hpp"
#include <charconv>
#include <sstream>
#include <unreal/package_evidence.hpp>

namespace
{
using dh::ErrorCode;
using dh::Result;
using dh::content::fold_ascii_case;

using dh::unreal_detail::normalize_path;
using dh::unreal_detail::safe_relative_entry;
using dh::unreal_detail::staged_mount;
using dh::unreal_detail::staged_package_id;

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

Result<std::string> checked_pak_mount(std::string_view point)
{
    auto mount = normalize_path(point);
    const auto relative = std::string_view(mount).substr(std::min(mount.size(), staged_mount.size()));
    if (!mount.starts_with(staged_mount) || !mount.ends_with('/') || relative.starts_with('/') ||
        relative.find("..") != relative.npos || relative.find(':') != relative.npos)
    {
        return Result<std::string>::failure(
            {ErrorCode::DependencyFailure, "Unrecognized UnrealPak mount: " + mount});
    }

    return Result<std::string>::success(std::move(mount));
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

Result<std::string_view> pak_entry_name(std::string_view message)
{
    constexpr std::string_view offset_marker = "\" offset: ";
    const auto end = message.find(offset_marker, 1);
    if (end == message.npos)
    {
        return Result<std::string_view>::failure(
            {ErrorCode::DependencyFailure, "Unrecognized UnrealPak entry"});
    }

    const auto offset = message.substr(end + offset_marker.size());
    std::uint64_t position{};
    const auto parsed_offset = std::from_chars(offset.data(), offset.data() + offset.size(), position);
    if (parsed_offset.ec != std::errc{} ||
        (parsed_offset.ptr != offset.data() + offset.size() && *parsed_offset.ptr != ','))
    {
        return Result<std::string_view>::failure(
            {ErrorCode::DependencyFailure, "Unrecognized UnrealPak entry offset"});
    }

    const auto entry = message.substr(1, end - 1);
    if (entry.find("<FileNamesNotLoaded>") != entry.npos)
    {
        return Result<std::string_view>::failure(
            {ErrorCode::DependencyFailure, "UnrealPak entry name is unavailable"});
    }

    return Result<std::string_view>::success(entry);
}

Result<void> record_pak_package(std::string_view entry, const std::string &mount, std::string_view project,
                                std::map<std::string, dh::PakPackage> &packages,
                                std::set<std::string> &sidecars)
{
    auto path = normalize_path(entry);
    if (!path.starts_with(staged_mount))
    {
        path = mount + path;
    }

    path = fold_ascii_case(std::string_view(path).substr(staged_mount.size()));
    if (!safe_relative_entry(path))
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "Unsafe UnrealPak entry: " + std::string(entry)});
    }

    const auto dot = path.rfind('.');
    const auto extension = std::string_view(path).substr(dot == path.npos ? path.size() : dot);
    const bool header = extension == ".uasset" || extension == ".umap";
    const bool sidecar = extension == ".uexp" || extension == ".ubulk" || extension == ".uptnl";
    if (!header && !sidecar)
    {
        return Result<void>::success();
    }

    auto package = staged_package_id(std::string_view(path).substr(0, dot), project);
    if (auto *error = package.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &id = *package.value_if();

    if (sidecar)
    {
        sidecars.insert(id);
    }
    else if (!packages.emplace(id, dh::PakPackage{std::string(entry), extension == ".umap"}).second)
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "Duplicate UnrealPak package header: " + id});
    }

    return Result<void>::success();
}

Result<void> read_pak_count(std::string_view message, std::optional<size_t> &count)
{
    if (!message.empty() && message.front() >= '0' && message.front() <= '9')
    {
        if (const auto declared = pak_listing_count(message))
        {
            if (count)
            {
                return Result<void>::failure(
                    {ErrorCode::DependencyFailure, "Duplicate UnrealPak file count"});
            }

            count = declared;
        }
    }

    return Result<void>::success();
}

Result<void> verify_pak_listing(std::string_view mount, size_t entries, std::optional<size_t> count,
                                const std::map<std::string, dh::PakPackage> &packages,
                                const std::set<std::string> &sidecars)
{
    if (mount.empty() || entries == 0 || count != entries)
    {
        return Result<void>::failure({ErrorCode::DependencyFailure, "Incomplete UnrealPak listing"});
    }

    for (const auto &id : sidecars)
    {
        if (!packages.contains(id))
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure, "UnrealPak package sidecar has no header: " + id});
        }
    }

    return Result<void>::success();
}
} // namespace

namespace dh
{
Result<std::map<std::string, PakPackage>> parse_pak_listing(std::string_view log, std::string_view project,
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
                return Result<std::map<std::string, PakPackage>>::failure(
                    {ErrorCode::DependencyFailure, "Duplicate or misplaced UnrealPak mount"});
            }

            auto path = checked_pak_mount(*point);
            if (auto *error = path.error_if())
            {
                return Result<std::map<std::string, PakPackage>>::failure(std::move(*error));
            }

            mount = std::move(*path.value_if());
            continue;
        }

        auto declared = read_pak_count(message, count);
        if (auto *error = declared.error_if())
        {
            return Result<std::map<std::string, PakPackage>>::failure(std::move(*error));
        }

        if (!message.starts_with('"'))
        {
            continue;
        }

        if (mount.empty() || count)
        {
            return Result<std::map<std::string, PakPackage>>::failure(
                {ErrorCode::DependencyFailure, "Unrecognized UnrealPak entry"});
        }

        auto entry = pak_entry_name(message);
        if (auto *error = entry.error_if())
        {
            return Result<std::map<std::string, PakPackage>>::failure(std::move(*error));
        }

        ++entries;
        auto recorded = record_pak_package(*entry.value_if(), mount, project_name, packages, sidecars);
        if (auto *error = recorded.error_if())
        {
            return Result<std::map<std::string, PakPackage>>::failure(std::move(*error));
        }
    }

    auto verified = verify_pak_listing(mount, entries, count, packages, sidecars);
    if (auto *error = verified.error_if())
    {
        return Result<std::map<std::string, PakPackage>>::failure(std::move(*error));
    }

    return Result<std::map<std::string, PakPackage>>::success(std::move(packages));
}

} // namespace dh
