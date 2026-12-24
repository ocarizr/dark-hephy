#include "selected_package.hpp"
#include <array>
#include <cwctype>
#include <fstream>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/publication_paths.hpp>

namespace dh::unreal_detail
{
using unreal_discovery::source_package_build;
using unreal_discovery::supports_io_store;

Result<std::string> stage_path(const fs::path &path)
{
    return platform::generic_path_to_utf8(path);
}

namespace
{
Error stage_error(std::string message, const fs::path &path)
{
    auto name = platform::path_to_utf8(path);
    if (name)
    {
        message += ": " + *name.value_if();
    }

    return {ErrorCode::DependencyFailure, std::move(message)};
}

struct IoStoreToc
{
    std::uint32_t chunks, partitions;
};

Result<IoStoreToc> read_io_store_toc(const fs::path &path, std::uint64_t bytes)
{
    // UE 5.9 FIoStoreTocHeader, version ReplaceIoChunkHashWithIoHash.
    constexpr unsigned version = 8, header_size = 144;
    constexpr unsigned compressed = 1, indexed = 8;
    constexpr unsigned header_size_offset = 20, entry_count_offset = 24;
    constexpr unsigned partition_count_offset = 52, flags_offset = 80;
    const std::string_view magic = "-==--==--==--==-";
    std::array<unsigned char, header_size> header{};
    std::ifstream stream(path, std::ios::binary);
    stream.read(reinterpret_cast<char *>(header.data()), header.size());
    const auto u32 = [&](size_t offset) {
        return std::uint32_t(header[offset]) | (std::uint32_t(header[offset + 1]) << 8) |
               (std::uint32_t(header[offset + 2]) << 16) | (std::uint32_t(header[offset + 3]) << 24);
    };
    const auto chunks = u32(entry_count_offset);
    const auto partitions = u32(partition_count_offset);
    constexpr unsigned chunk_id_bytes = 12;
    if (!stream || bytes < header_size || !std::equal(magic.begin(), magic.end(), header.begin()) ||
        header[magic.size()] != version || u32(header_size_offset) != header_size ||
        (header[flags_offset] & ~(compressed | indexed)) != 0 || chunks == 0 ||
        (bytes - header_size) / chunk_id_bytes < chunks || partitions == 0)
    {
        return Result<IoStoreToc>::failure(
            stage_error("Invalid or unsupported IoStore TOC", path.filename()));
    }

    return Result<IoStoreToc>::success(IoStoreToc{chunks, partitions});
}

Result<void> require_container_probe(std::string_view evidence, std::string_view completion)
{
    if (evidence.find(completion) == evidence.npos || evidence.find("Error:") != evidence.npos ||
        evidence.find("LogIoStore: Warning:") != evidence.npos ||
        evidence.find("LogPakFile: Warning:") != evidence.npos)
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "UnrealPak did not verify the staged container"});
    }

    return Result<void>::success();
}

Result<void> verify_probe_log(const fs::path &path, std::string_view completion)
{
    auto text = read_evidence(path);
    if (auto *error = text.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return require_container_probe(*text.value_if(), completion);
}

using Payloads = std::map<fs::path, std::uint64_t>;

struct Containers
{
    std::set<fs::path> paks, tocs;
    Payloads payloads;
};

Result<void> collect_stage_entry(const fs::path &stage, const fs::path &path, Containers &containers,
                                 StageInventory &inventory)
{
    auto ext = path.extension().native();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    constexpr std::wstring_view loose[]{L".umap", L".uasset", L".uexp", L".ubulk", L".uptnl"};
    if (std::ranges::find(loose, ext) != std::end(loose))
    {
        return Result<void>::failure(stage_error("Unsupported loose package evidence", path));
    }

    auto digest = artifacts::measure(path);
    if (auto *error = digest.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto name = stage_path(path.lexically_relative(stage));
    if (auto *error = name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto bytes = digest.value_if()->bytes;
    inventory.files.emplace(std::move(*name.value_if()), std::move(*digest.value_if()));
    if (ext == L".pak")
    {
        containers.paks.insert(path);
    }
    else if (ext == L".utoc")
    {
        containers.tocs.insert(path);
    }
    else if (ext == L".ucas")
    {
        auto base = path;
        base.replace_extension();
        if (!containers.payloads.emplace(base, bytes).second || bytes == 0)
        {
            return Result<void>::failure(stage_error("Invalid IoStore payload", path.filename()));
        }
    }

    return Result<void>::success();
}

Result<Containers> collect_stage_files(const fs::path &stage, StageInventory &inventory)
{
    Containers containers;
    std::error_code status;
    const fs::recursive_directory_iterator end;
    for (fs::recursive_directory_iterator item(stage, status); item != end && !status; item.increment(status))
    {
        const auto &path = item->path();
        auto plain = require_plain_path(path);
        if (auto *error = plain.error_if())
        {
            return Result<Containers>::failure(std::move(*error));
        }

        if (item->is_regular_file(status))
        {
            auto observed = collect_stage_entry(stage, path, containers, inventory);
            if (auto *error = observed.error_if())
            {
                return Result<Containers>::failure(std::move(*error));
            }
        }

        if (status)
        {
            break;
        }
    }

    if (status)
    {
        return Result<Containers>::failure(
            stage_error("Cannot inspect package stage: " + status.message(), stage));
    }

    return Result<Containers>::success(std::move(containers));
}

Result<std::vector<std::uint64_t>> take_payloads(const fs::path &path, const IoStoreToc &toc,
                                                 Payloads &payloads)
{
    if (toc.partitions > payloads.size())
    {
        return Result<std::vector<std::uint64_t>>::failure(
            {ErrorCode::DependencyFailure, "Missing staged IoStore partitions"});
    }

    std::vector<std::uint64_t> sizes;
    for (std::uint32_t part = 0; part < toc.partitions; ++part)
    {
        auto base = path;
        base.replace_extension();
        if (part != 0)
        {
            base += L"_s" + std::to_wstring(part);
        }

        const auto node = payloads.extract(base);
        if (node.empty())
        {
            return Result<std::vector<std::uint64_t>>::failure(
                stage_error("Missing or shared IoStore payload", base.filename()));
        }

        sizes.push_back(node.mapped());
    }

    return Result<std::vector<std::uint64_t>>::success(std::move(sizes));
}

struct StageInspector
{
    const fs::path &output;
    const fs::path &stage;
    std::string_view project;
    const SelectedPackageBuild &build;
    StageInventory &inventory;
    const UnrealProcessContext &process;
    fs::path pak_tool;

    Result<void> probe(const std::string &name, std::vector<std::string> args) const
    {
        auto log = platform::path_to_utf8(output / (name + ".log"));
        if (auto *error = log.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        args.insert(args.end(), {"-unattended", "-abslog=" + *log.value_if()});
        if (&build == &source_package_build)
        {
            // The unencrypted inventory tools need no optional PlatformCrypto program module.
            args.emplace_back("-DisablePlugins=PlatformCrypto");
        }

        return invoke(output, name, pak_tool, args, process, 120000);
    }

    Result<void> add(const std::map<std::string, PakPackage> &entries, const fs::path &path,
                     const std::string &listing) const
    {
        auto archive = platform::path_to_utf8(path.lexically_relative(stage));
        if (auto *error = archive.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        for (const auto &[id, package] : entries)
        {
            if (!inventory.packages.emplace(id, ObservedPackage{package, *archive.value_if(), listing})
                     .second)
            {
                return Result<void>::failure(
                    {ErrorCode::DependencyFailure, "Duplicate staged package: " + id});
            }
        }

        return Result<void>::success();
    }

    Result<void> inspect_pak(const fs::path &path, const std::string &name) const
    {
        const auto listing = name + ".stdout.log";
        auto archive = platform::path_to_utf8(path);
        if (auto *error = archive.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        std::vector<std::string> args{*archive.value_if(), "-List"};
        if (build.pak_listing == PakListingFormat::LegacyMount)
        {
            args.insert(args.end(), {"-stdout", "-FullStdOutLogOutput", "-NoLogTimes"});
        }

        if (supports_io_store(build))
        {
            args.emplace_back("-ExcludeDeleted");
        }

        auto listed = probe(name, std::move(args));
        if (auto *error = listed.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto log = read_evidence(output / listing);
        if (auto *error = log.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (supports_io_store(build))
        {
            auto verified = require_container_probe(*log.value_if(), "UnrealPak executed in ");
            if (auto *error = verified.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        auto parsed = parse_pak_listing(*log.value_if(), project, build.pak_listing);
        if (auto *error = parsed.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto recorded = add(*parsed.value_if(), path, listing);
        if (auto *error = recorded.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (supports_io_store(build))
        {
            const auto test = name + "-verify";
            auto checked = probe(test, {*archive.value_if(), "-Verify"});
            if (auto *error = checked.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            return verify_probe_log(output / (test + ".stdout.log"), " healthy, ");
        }

        return Result<void>::success();
    }

    Result<size_t> inspect_io_container(const fs::path &path, const std::string &name,
                                        Payloads &payloads) const
    {
        auto name_in_stage = stage_path(path.lexically_relative(stage));
        if (auto *error = name_in_stage.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        const auto evidence = inventory.files.find(*name_in_stage.value_if());
        if (evidence == inventory.files.end())
        {
            return Result<size_t>::failure(stage_error("Missing staged IoStore TOC evidence", path));
        }

        auto toc = read_io_store_toc(path, evidence->second.bytes);
        if (auto *error = toc.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        auto sizes = take_payloads(path, *toc.value_if(), payloads);
        if (auto *error = sizes.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        const auto listing = name + ".csv";
        auto container = platform::path_to_utf8(path);
        if (auto *error = container.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        auto output_list = platform::path_to_utf8(output / listing);
        if (auto *error = output_list.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        auto listed =
            probe(name, {"-ListContainer=" + *container.value_if(), "-Csv=" + *output_list.value_if()});
        if (auto *error = listed.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        auto verified = verify_probe_log(output / (name + ".stdout.log"), "Listing container '");
        if (auto *error = verified.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        auto entries = read_evidence(output / listing);
        if (auto *error = entries.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        auto stem = platform::path_to_utf8(path.stem());
        if (auto *error = stem.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        auto packages = parse_io_store_listing(*entries.value_if(), project, *stem.value_if(),
                                               toc.value_if()->chunks, *sizes.value_if());
        if (auto *error = packages.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        const auto test = name + "-verify";
        auto profiled = probe(test, {"IoStore", "-ProfileReadSpeed", "-Container=" + *container.value_if(),
                                     "-Validate", "-MaxJobCount=32"});
        if (auto *error = profiled.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        auto checked = verify_probe_log(output / (test + ".stdout.log"), "Jobs Remaining: 0");
        if (auto *error = checked.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        auto recorded = add(*packages.value_if(), path, listing);
        if (auto *error = recorded.error_if())
        {
            return Result<size_t>::failure(std::move(*error));
        }

        return Result<size_t>::success(packages.value_if()->size());
    }
};

Result<void> inspect_containers(Containers &containers, const StageInspector &inspector,
                                PackageContainer actual, std::string_view project)
{
    size_t index = 0;
    for (const auto &path : containers.paks)
    {
        auto inspected = inspector.inspect_pak(path, "pak-" + std::to_string(index++));
        if (auto *error = inspected.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto project_directory = platform::path_from_utf8(project);
    if (auto *error = project_directory.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto global =
        inspector.stage / windows_game_stage / *project_directory.value_if() / "Content/Paks/global.utoc";
    if (actual == PackageContainer::IoStore &&
        (!containers.tocs.contains(global) || containers.tocs.size() < 2))
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "IoStore stage requires global metadata and game containers"});
    }

    index = 0;
    size_t io_packages = 0;
    for (const auto &path : containers.tocs)
    {
        if (path.stem() == "global" && path != global)
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure, "Multiple staged IoStore global TOCs"});
        }

        auto count =
            inspector.inspect_io_container(path, "iostore-" + std::to_string(index++), containers.payloads);
        if (auto *error = count.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        io_packages += *count.value_if();
    }

    if (!containers.payloads.empty() || (actual == PackageContainer::IoStore && io_packages == 0) ||
        inspector.inventory.packages.empty())
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "Orphan IoStore payload or empty staged package inventory"});
    }

    return Result<void>::success();
}
} // namespace

Result<void> inspect_stage(const UnrealTools &tools, const fs::path &output, const fs::path &stage,
                           std::string_view project, const SelectedPackageBuild &build,
                           PackageContainer requested, StageInventory &inventory,
                           const UnrealProcessContext &process)
{
    auto collected = collect_stage_files(stage, inventory);
    if (auto *error = collected.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto &containers = *collected.value_if();
    if (containers.paks.empty())
    {
        return Result<void>::failure({ErrorCode::DependencyFailure, "No staged Pak archive"});
    }

    const auto actual = containers.tocs.empty() ? PackageContainer::Pak : PackageContainer::IoStore;
    inventory.mode = actual;
    if ((requested != PackageContainer::ProjectDefault && actual != requested) ||
        (actual == PackageContainer::IoStore && !supports_io_store(build)))
    {
        return Result<void>::failure({ErrorCode::DependencyFailure,
                                      "Staged container mode differs from the qualified package request"});
    }

    const StageInspector inspector{output,
                                   stage,
                                   project,
                                   build,
                                   inventory,
                                   process,
                                   tools.root / "Engine/Binaries/Win64/UnrealPak.exe"};
    return inspect_containers(containers, inspector, actual, project);
}
} // namespace dh::unreal_detail
