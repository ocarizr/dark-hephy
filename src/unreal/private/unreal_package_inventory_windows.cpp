#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "unreal_selected_package.hpp"
#include <array>
#include <cwctype>
#include <fstream>

namespace dh::unreal_detail
{
using unreal_discovery::source_package_build;
using unreal_discovery::supports_io_store;

std::string stage_path(const fs::path &path)
{
    const auto value = path.generic_u8string();
    return {value.begin(), value.end()};
}

namespace
{
struct IoStoreToc
{
    std::uint32_t chunks, partitions;
};

IoStoreToc read_io_store_toc(const fs::path &path, std::uint64_t bytes)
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
    if (!stream || !std::equal(magic.begin(), magic.end(), header.begin()) ||
        header[magic.size()] != version || u32(header_size_offset) != header_size ||
        (header[flags_offset] & ~(compressed | indexed)) != 0 || chunks == 0 ||
        (bytes - header_size) / chunk_id_bytes < chunks || partitions == 0)
    {
        throw std::runtime_error("Invalid or unsupported IoStore TOC: " + utf8(path.filename()));
    }

    return {chunks, partitions};
}

void require_container_probe(std::string_view evidence, std::string_view completion)
{
    if (evidence.find(completion) == evidence.npos || evidence.find("Error:") != evidence.npos ||
        evidence.find("LogIoStore: Warning:") != evidence.npos ||
        evidence.find("LogPakFile: Warning:") != evidence.npos)
    {
        throw std::runtime_error("UnrealPak did not verify the staged container");
    }
}

using Payloads = std::map<fs::path, std::uint64_t>;

struct Containers
{
    std::set<fs::path> paks, tocs;
    Payloads payloads;
};

Containers collect_stage_files(const fs::path &stage, StageInventory &inventory)
{
    Containers containers;
    for (const auto &item : fs::recursive_directory_iterator(stage))
    {
        const auto &path = item.path();
        require_plain_path(path);
        if (!item.is_regular_file())
        {
            continue;
        }

        auto ext = path.extension().wstring();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
        if (ext == L".umap" || ext == L".uasset" || ext == L".uexp" || ext == L".ubulk" || ext == L".uptnl")
        {
            throw std::runtime_error("Unsupported loose package evidence: " + path.string());
        }

        const auto digest = dh::artifacts::measure(path);
        inventory.files.emplace(stage_path(path.lexically_relative(stage)), digest);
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
            if (!containers.payloads.emplace(base, digest.bytes).second || digest.bytes == 0)
            {
                throw std::runtime_error("Invalid IoStore payload: " + utf8(path.filename()));
            }
        }
    }

    return containers;
}

std::vector<std::uint64_t> take_payloads(const fs::path &path, const IoStoreToc &toc, Payloads &payloads)
{
    if (toc.partitions > payloads.size())
    {
        throw std::runtime_error("Missing staged IoStore partitions");
    }

    std::vector<std::uint64_t> sizes;
    for (std::uint32_t part = 0; part < toc.partitions; ++part)
    {
        auto base = path;
        base.replace_extension();
        if (part != 0)
        {
            base += "_s" + std::to_string(part);
        }

        const auto node = payloads.extract(base);
        if (node.empty())
        {
            throw std::runtime_error("Missing or shared IoStore payload: " + utf8(base.filename()));
        }

        sizes.push_back(node.mapped());
    }

    return sizes;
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

    void probe(const std::string &name, std::vector<std::string> args) const
    {
        args.insert(args.end(), {"-unattended", "-abslog=" + utf8(output / (name + ".log"))});
        if (&build == &source_package_build)
        {
            // The unencrypted inventory tools need no optional PlatformCrypto program module.
            args.emplace_back("-DisablePlugins=PlatformCrypto");
        }

        invoke(output, name, pak_tool, args, process, 120000);
    }

    void add(const std::map<std::string, PakPackage> &entries, const fs::path &path,
             const std::string &listing) const
    {
        for (const auto &[id, package] : entries)
        {
            if (!inventory.packages
                     .emplace(id, ObservedPackage{package, utf8(path.lexically_relative(stage)), listing})
                     .second)
            {
                throw std::runtime_error("Duplicate staged package: " + id);
            }
        }
    }

    void inspect_paks(const std::set<fs::path> &paks) const
    {
        size_t index = 0;
        for (const auto &path : paks)
        {
            const auto name = "pak-" + std::to_string(index++);
            const auto listing = name + ".stdout.log";
            std::vector<std::string> args{utf8(path), "-List"};
            if (build.pak_listing == dh::PakListingFormat::LegacyMount)
            {
                args.insert(args.end(), {"-stdout", "-FullStdOutLogOutput", "-NoLogTimes"});
            }

            if (supports_io_store(build))
            {
                args.emplace_back("-ExcludeDeleted");
            }

            probe(name, std::move(args));
            const auto log = read_evidence(output / listing);
            if (supports_io_store(build))
            {
                require_container_probe(log, "UnrealPak executed in ");
            }

            add(dh::parse_pak_listing(log, project, build.pak_listing), path, listing);
            if (supports_io_store(build))
            {
                const auto test = name + "-verify";
                probe(test, {utf8(path), "-Verify"});
                require_container_probe(read_evidence(output / (test + ".stdout.log")), " healthy, ");
            }
        }
    }

    size_t inspect_io_store(const std::set<fs::path> &tocs, const fs::path &global, Payloads &payloads) const
    {
        size_t index = 0;
        size_t io_packages = 0;
        for (const auto &path : tocs)
        {
            if (path.stem() == "global" && path != global)
            {
                throw std::runtime_error("Multiple staged IoStore global TOCs");
            }

            const auto toc =
                read_io_store_toc(path, inventory.files.at(stage_path(path.lexically_relative(stage))).bytes);
            const auto sizes = take_payloads(path, toc, payloads);
            const auto name = "iostore-" + std::to_string(index++);
            const auto listing = name + ".csv";
            probe(name, {"-ListContainer=" + utf8(path), "-Csv=" + utf8(output / listing)});
            require_container_probe(read_evidence(output / (name + ".stdout.log")), "Listing container '");
            const auto entries = dh::parse_io_store_listing(read_evidence(output / listing), project,
                                                            utf8(path.stem()), toc.chunks, sizes);
            const auto test = name + "-verify";
            probe(test, {"IoStore", "-ProfileReadSpeed", "-Container=" + utf8(path), "-Validate",
                         "-MaxJobCount=32"});
            require_container_probe(read_evidence(output / (test + ".stdout.log")), "Jobs Remaining: 0");
            io_packages += entries.size();
            add(entries, path, listing);
        }

        return io_packages;
    }
};

} // namespace

void inspect_stage(const dh::UnrealTools &tools, const fs::path &output, const fs::path &stage,
                   std::string_view project, const SelectedPackageBuild &build,
                   dh::PackageContainer requested, StageInventory &inventory,
                   const dh::UnrealProcessContext &process)
{
    using dh::PackageContainer;
    auto [paks, tocs, payloads] = collect_stage_files(stage, inventory);
    if (paks.empty())
    {
        throw std::runtime_error("No staged Pak archive");
    }

    const auto actual = tocs.empty() ? PackageContainer::Pak : PackageContainer::IoStore;
    inventory.mode = actual;
    if ((requested != PackageContainer::ProjectDefault && actual != requested) ||
        (actual == PackageContainer::IoStore && !supports_io_store(build)))
    {
        throw std::runtime_error("Staged container mode differs from the qualified package request");
    }

    const StageInspector inspector{output,
                                   stage,
                                   project,
                                   build,
                                   inventory,
                                   process,
                                   tools.root / "Engine/Binaries/Win64/UnrealPak.exe"};
    inspector.inspect_paks(paks);

    const auto global = stage / windows_game_stage / dh::from_utf8(project) / "Content/Paks/global.utoc";
    if (actual == PackageContainer::IoStore && (!tocs.contains(global) || tocs.size() < 2))
    {
        throw std::runtime_error("IoStore stage requires global metadata and game containers");
    }

    const auto io_packages = inspector.inspect_io_store(tocs, global, payloads);
    if (!payloads.empty() || (actual == PackageContainer::IoStore && io_packages == 0) ||
        inventory.packages.empty())
    {
        throw std::runtime_error("Orphan IoStore payload or empty staged package inventory");
    }
}
} // namespace dh::unreal_detail
