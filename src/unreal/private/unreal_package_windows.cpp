#include "darkhephy/unreal/unreal.hpp"
#include "darkhephy/unreal/unreal_environment.hpp"
#include "unreal_detail.hpp"
#include "unreal_package_product.hpp"
#include "unreal_packaging_discovery.hpp"
#include "unreal_target_metadata.hpp"
#ifdef _WIN32
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include <algorithm>
#include <array>
#include <cwctype>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <ranges>
#include <span>
#include <sstream>
#include <stdexcept>
#include <windows.h>

namespace fs = std::filesystem;

namespace
{
using dh::artifacts::json_string;
using dh::unreal_detail::launch;
using dh::unreal_detail::utf8;
using dh::unreal_discovery::NullRhiShaderModel;
using dh::unreal_discovery::selected_package_build;
using dh::unreal_discovery::SelectedPackageBuild;
using dh::unreal_discovery::source_package_build;
using dh::unreal_discovery::supports_io_store;

constexpr auto stage_directory = "stage";
constexpr auto windows_game_stage = "Windows";
constexpr auto staged_binaries_directory = "Binaries/Win64";
constexpr auto stock_game_target = "UnrealGame";
constexpr const char *project_inputs[]{"Config",    "Content", "Source",       "Plugins",  "Build",
                                       "Platforms", "Shaders", "Localization", "Binaries", "Restricted"};

void write_evidence(const fs::path &path, std::string_view content)
{
    std::ofstream stream(path, std::ios::binary);
    stream << content;
    stream.close();
    if (!stream)
    {
        throw std::runtime_error("Could not write " + path.string());
    }
}

std::string read_evidence(const fs::path &path)
{
    std::ifstream stream(path, std::ios::binary);
    std::ostringstream text;
    text << stream.rdbuf();
    if (!stream || !text)
    {
        throw std::runtime_error("Unreadable or empty evidence: " + path.string());
    }

    auto result = text.str();
    if (result.starts_with("\xef\xbb\xbf"))
    {
        result.erase(0, 3);
    }

    return result;
}

void invoke(const fs::path &output, std::string name, const fs::path &exe,
            const std::vector<std::string> &args, const dh::UnrealProcessContext &process,
            unsigned timeout_ms = 0)
{
    std::string receipt = "{\"cwd\":" + json_string(utf8(output)) + ",\"argv\":[" + json_string(utf8(exe));
    for (const auto &arg : args)
    {
        receipt += "," + json_string(arg);
    }

    write_evidence(output / (name + ".argv.json"), receipt + "]}\n");
    const auto status = launch(exe, args, process, output / (name + ".stdout.log"), timeout_ms);
    write_evidence(output / (name + ".exit.json"), "{\"status\":" + std::to_string(status) + "}\n");
    if (status != 0)
    {
        throw std::runtime_error(name + " failed. See " + (output / (name + ".stdout.log")).string());
    }
}

void create_fresh_directory(const fs::path &directory)
{
    if (!fs::create_directory(directory))
    {
        throw std::runtime_error("Package directory already exists: " + directory.string());
    }
}

void invoke_uat(const dh::UnrealTools &tools, const fs::path &output, const std::string &name,
                std::vector<std::string> args, const dh::UnrealProcessContext &process)
{
    const auto saved = output / (name + "-saved");
    const auto logs = output / (name + "-logs");
    create_fresh_directory(saved);
    create_fresh_directory(logs);
    args.insert(args.begin(), {utf8(tools.automation), "-WaitForUATMutex",
                               "uebp_LOCAL_ROOT=" + utf8(tools.root), "uebp_EngineSavedFolder=" + utf8(saved),
                               "uebp_LogFolder=" + utf8(logs), "uebp_FinalLogFolder=" + utf8(logs)});
    invoke(output, name, tools.dotnet, args, process);
}

void require_plain_path(const fs::path &path)
{
    const auto attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
    {
        throw std::runtime_error("Unreadable or linked package input or evidence: " + path.string());
    }
}

void copy_package_tree(const fs::path &from, const fs::path &to)
{
    require_plain_path(from);
    if (fs::is_regular_file(from))
    {
        fs::copy_file(from, to);
    }
    else if (fs::is_directory(from))
    {
        create_fresh_directory(to);
        for (const auto &entry : fs::directory_iterator(from))
        {
            copy_package_tree(entry.path(), to / entry.path().filename());
        }
    }
    else
    {
        throw std::runtime_error("Unsupported package input: " + from.string());
    }
}

void prepare_package_project(const fs::path &source, const fs::path &project,
                             const dh::ResolvedPackageOptions &options)
{
    create_fresh_directory(project.parent_path());
    copy_package_tree(source, project);
    for (const auto *name : project_inputs)
    {
        const auto path = source.parent_path() / name;
        if (fs::exists(fs::symlink_status(path)))
        {
            copy_package_tree(path, project.parent_path() / name);
        }
    }

    if (options.boot)
    {
        const auto boot = options.boot->asset_id;
        dh::package_id(boot);
        fs::create_directory(project.parent_path() / "Config");
        const auto config = project.parent_path() / "Config/DefaultEngine.ini";
        if (fs::exists(config))
        {
            std::ifstream existing(config, std::ios::binary);
            const std::string content{std::istreambuf_iterator<char>(existing),
                                      std::istreambuf_iterator<char>()};
            if (!existing || content.find('\0') != std::string::npos)
            {
                throw std::runtime_error("Unsupported encoding for " + config.string());
            }
        }

        std::ofstream ini(config, std::ios::binary | std::ios::app);
        ini << "\r\n[/Script/EngineSettings.GameMapsSettings]\r\nGameDefaultMap=" << boot << "\r\n";
        ini.close();
        if (!ini)
        {
            throw std::runtime_error("Could not set invocation-local boot map: " + config.string());
        }
    }
}

std::string list_cook(const dh::UnrealTools &tools, const fs::path &project, const fs::path &output,
                      const std::string &name, const std::string &maps, bool dump_graph,
                      std::string_view cook_instigators, const dh::UnrealProcessContext &process)
{
    std::vector<std::string> args{utf8(project),
                                  "-run=Cook",
                                  "-CookList",
                                  std::string(cook_instigators),
                                  "-Map=" + maps,
                                  "-TargetPlatform=Windows",
                                  "-SkipEditorContent",
                                  "-NoLogTimes",
                                  "-stdout",
                                  "-unattended",
                                  "-abslog=" + utf8(output / (name + ".log"))};
    if (dump_graph)
    {
        args.emplace_back("-DumpAssetRegistry");
    }

    invoke(output, name, tools.editor, args, process);
    return read_evidence(output / (name + ".stdout.log"));
}

dh::PackageGraph read_source_graph(const fs::path &project)
{
    const auto reports = project.parent_path() / "Saved/Reports/AssetRegistryStatePages";
    std::ostringstream pages;
    for (unsigned page = 0;; ++page)
    {
        std::ostringstream name;
        name << "Page_" << std::setw(5) << std::setfill('0') << page << ".txt";
        const auto path = reports / name.str();
        if (!fs::exists(path))
        {
            break;
        }

        const auto content = read_evidence(path);
        pages << content;
        if (!content.ends_with('\n'))
        {
            pages << '\n';
        }
    }

    std::istringstream input(std::move(pages).str());
    return dh::source_package_graph(input);
}

void require_supported_dependencies(const dh::PackageGraph &graph, const dh::ExpectedPackages &expected)
{
    for (const auto &[id, evidence] : expected)
    {
        if (!evidence.required || !id.starts_with("/game/"))
        {
            continue;
        }

        for (const auto *directory : {"/game/__externalactors__/", "/game/__externalobjects__/"})
        {
            const std::string prefix = directory + id.substr(6) + "/";
            const auto candidate = graph.lower_bound(prefix);
            if (candidate != graph.end() && candidate->first.starts_with(prefix))
            {
                throw std::runtime_error("External actor or object dependencies are unsupported for " + id);
            }
        }
    }
}

struct ObservedPackage
{
    dh::PakPackage package;
    std::string archive, listing;
};

std::string stage_path(const fs::path &path)
{
    const auto value = path.generic_u8string();
    return {value.begin(), value.end()};
}

struct StageInventory
{
    std::map<std::string, ObservedPackage> packages;
    dh::artifacts::FileInventory files;
    std::optional<dh::PackageContainer> mode;
};

using dh::unreal_detail::content_report_filename;

struct ContentReport
{
    dh::artifacts::ContentQualification qualification;
    std::set<std::string> explained;
    size_t blocked;
};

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

void inspect_stage(const dh::UnrealTools &tools, const fs::path &output, const fs::path &stage,
                   std::string_view project, const SelectedPackageBuild &build,
                   dh::PackageContainer requested, StageInventory &inventory,
                   const dh::UnrealProcessContext &process)
{
    using dh::PackageContainer;
    const auto pak_tool = tools.root / "Engine/Binaries/Win64/UnrealPak.exe";
    std::set<fs::path> paks, tocs;
    std::map<fs::path, std::uint64_t> payloads;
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
            paks.insert(path);
        }
        else if (ext == L".utoc")
        {
            tocs.insert(path);
        }
        else if (ext == L".ucas")
        {
            auto base = path;
            base.replace_extension();
            if (!payloads.emplace(base, digest.bytes).second || digest.bytes == 0)
            {
                throw std::runtime_error("Invalid IoStore payload: " + utf8(path.filename()));
            }
        }
    }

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

    const auto add = [&](const auto &entries, const fs::path &path, const std::string &listing) {
        for (const auto &[id, package] : entries)
        {
            if (!inventory.packages
                     .emplace(id, ObservedPackage{package, utf8(path.lexically_relative(stage)), listing})
                     .second)
            {
                throw std::runtime_error("Duplicate staged package: " + id);
            }
        }
    };

    const auto run_probe = [&](const std::string &name, std::vector<std::string> args) {
        args.insert(args.end(), {"-unattended", "-abslog=" + utf8(output / (name + ".log"))});
        if (&build == &source_package_build)
        {
            // The unencrypted inventory tools need no optional PlatformCrypto program module.
            args.emplace_back("-DisablePlugins=PlatformCrypto");
        }

        invoke(output, name, pak_tool, args, process, 120000);
    };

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

        run_probe(name, std::move(args));
        const auto log = read_evidence(output / listing);
        if (supports_io_store(build))
        {
            require_container_probe(log, "UnrealPak executed in ");
        }

        add(dh::parse_pak_listing(log, project, build.pak_listing), path, listing);
        if (supports_io_store(build))
        {
            const auto test = name + "-verify";
            run_probe(test, {utf8(path), "-Verify"});
            require_container_probe(read_evidence(output / (test + ".stdout.log")), " healthy, ");
        }
    }

    const auto global = stage / windows_game_stage / dh::from_utf8(project) / "Content/Paks/global.utoc";
    if (actual == PackageContainer::IoStore && (!tocs.contains(global) || tocs.size() < 2))
    {
        throw std::runtime_error("IoStore stage requires global metadata and game containers");
    }

    index = 0;
    size_t io_packages = 0;
    for (const auto &path : tocs)
    {
        if (path.stem() == "global" && path != global)
        {
            throw std::runtime_error("Multiple staged IoStore global TOCs");
        }

        const auto toc =
            read_io_store_toc(path, inventory.files.at(stage_path(path.lexically_relative(stage))).bytes);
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

        const auto name = "iostore-" + std::to_string(index++);
        const auto listing = name + ".csv";
        run_probe(name, {"-ListContainer=" + utf8(path), "-Csv=" + utf8(output / listing)});
        require_container_probe(read_evidence(output / (name + ".stdout.log")), "Listing container '");
        const auto entries = dh::parse_io_store_listing(read_evidence(output / listing), project,
                                                        utf8(path.stem()), toc.chunks, sizes);
        const auto test = name + "-verify";
        run_probe(test, {"IoStore", "-ProfileReadSpeed", "-Container=" + utf8(path), "-Validate",
                         "-MaxJobCount=32"});
        require_container_probe(read_evidence(output / (test + ".stdout.log")), "Jobs Remaining: 0");
        io_packages += entries.size();
        add(entries, path, listing);
    }

    if (!payloads.empty() || (actual == PackageContainer::IoStore && io_packages == 0) ||
        inventory.packages.empty())
    {
        throw std::runtime_error("Orphan IoStore payload or empty staged package inventory");
    }
}

struct StagedGame
{
    fs::path executable;
    std::optional<std::string> project_argument{};
};

StagedGame staged_game(const fs::path &stage, const fs::path &project, const dh::ResolvedBuild &variant)
{
    using namespace dh::build;
    const auto name = variant.target.value_or(utf8(project.stem()));
    const auto configuration = variant.specification.configuration;
    auto binary = name;
    if (configuration != BuildConfiguration::Development)
    {
        binary += "-Win64-" + std::string(dh::build::configuration_label(configuration));
    }

    const auto platform_root = stage / windows_game_stage;
    const auto filename = dh::from_utf8(binary + ".exe");
    const auto project_game = platform_root / project.stem() / staged_binaries_directory / filename;
    if (!variant.target || name != stock_game_target)
    {
        return {project_game};
    }

    const auto engine_game = platform_root / "Engine" / staged_binaries_directory / filename;
    const bool project_executable = fs::is_regular_file(project_game);
    const bool engine_executable = fs::is_regular_file(engine_game);
    if (project_executable == engine_executable)
    {
        throw std::runtime_error("Expected one staged executable for " + binary);
    }

    // The stock game needs the same relative project argument as the Windows bootstrapper.
    auto argument = fs::path("../../..") / project.stem() / project.filename();
    return {project_executable ? project_game : engine_game, utf8(argument.make_preferred())};
}

// UAT keeps target receipts with the build outputs. Correlate them with executables
// recorded in the strict stage inventory, ignoring receipts for unstaged binaries.
std::optional<std::string> staged_target(const fs::path &engine, const fs::path &project,
                                         const dh::build::Identity &identity, const StageInventory &inventory,
                                         bool named, const SelectedPackageBuild &build)
{
    namespace metadata = dh::unreal_target_metadata;
    const auto project_binaries = project.parent_path() / staged_binaries_directory;
    const auto engine_binaries = engine / "Engine" / staged_binaries_directory;
    const auto project_stage = fs::path(windows_game_stage) / project.stem() / staged_binaries_directory;
    const auto engine_stage = fs::path(windows_game_stage) / "Engine" / staged_binaries_directory;
    std::string suffix;
    if (identity.configuration != dh::build::BuildConfiguration::Development)
    {
        suffix = "-Win64-" + std::string(dh::build::configuration_label(identity.configuration));
    }

    std::set<std::string> targets;
    for (const auto &[name, evidence] : inventory.files)
    {
        const auto executable = dh::from_utf8(name);
        const auto parent = executable.parent_path();
        if (evidence.bytes == 0 || executable.extension() != ".exe" ||
            (parent != project_stage && parent != engine_stage))
        {
            continue;
        }

        auto target = utf8(executable.stem());
        if (!target.ends_with(suffix))
        {
            continue;
        }

        target.resize(target.size() - suffix.size());
        if (target.empty() || (parent == engine_stage && target != stock_game_target))
        {
            continue;
        }

        const auto receipt_name = dh::from_utf8(target + suffix + ".target");
        auto receipt = project_binaries / receipt_name;
        if (!fs::is_regular_file(receipt) && target == stock_game_target)
        {
            receipt = engine_binaries / receipt_name;
        }

        if (!fs::is_regular_file(receipt))
        {
            continue;
        }

        require_plain_path(receipt);
        const auto text = metadata::read(receipt);
        const auto fields = metadata::json_fields(text);
        const auto field = [&](std::string_view key) {
            return metadata::json_string(fields, key).value_or("");
        };
        const auto architecture = field("Architecture");
        if (named || supports_io_store(build))
        {
            const bool engine_launch = parent == engine_stage;
            const auto launch_marker = engine_launch ? "$(EngineDir)/" : "$(ProjectDir)/";
            const auto launch = std::string(launch_marker) + "Binaries/Win64/" + utf8(executable.filename());
            const auto receipt_project = field("Project");
            if (field("Launch") != launch ||
                (receipt_project.empty()
                     ? !engine_launch
                     : !fs::equivalent(receipt.parent_path() / dh::from_utf8(receipt_project), project)))
            {
                continue;
            }
        }

        if (supports_io_store(build))
        {
            const auto engine_identity = dh::qualified_unreal_identity(build.build);
            const auto version = fields.find("Version");
            if (version == fields.end())
            {
                continue;
            }

            const auto observed = metadata::json_fields(version->second);
            const auto equals = [&](std::string_view key, unsigned number) {
                const auto found = observed.find(key);
                return found != observed.end() && found->second == std::to_string(number);
            };
            const auto build_id = metadata::json_string(observed, "BuildId");
            const auto binary = receipt.parent_path() / executable.filename();
            if (architecture != dh::build::architecture_name(identity.architecture) ||
                !equals("MajorVersion", engine_identity.version.major) ||
                !equals("MinorVersion", engine_identity.version.minor) ||
                !equals("PatchVersion", engine_identity.version.patch) ||
                !equals("Changelist", engine_identity.changelist) ||
                (!engine_identity.build_id.empty() && build_id != engine_identity.build_id) ||
                !fs::is_regular_file(binary))
            {
                continue;
            }

            require_plain_path(binary);
            if (dh::artifacts::measure(binary) != evidence)
            {
                continue;
            }
        }

        if (field("TargetName") == target && field("Platform") == "Win64" &&
            metadata::role(field("TargetType")) == identity.role &&
            metadata::configuration(field("Configuration")) == identity.configuration &&
            (architecture.empty() || architecture == dh::build::architecture_name(identity.architecture)))
        {
            targets.insert(std::move(target));
        }
    }

    return targets.size() == 1 ? std::optional(*targets.begin()) : std::nullopt;
}

void write_observed_evidence(std::ostream &report, const ObservedPackage &evidence)
{
    report << "{\"archive\":" << json_string(evidence.archive)
           << ",\"entry\":" << json_string(evidence.package.entry)
           << ",\"listing\":" << json_string(evidence.listing) << '}';
}

void write_sequence(std::ostream &report, std::string_view field, auto &&values)
{
    report << ",\n" << json_string(field) << ":[";
    std::string_view comma;
    for (const auto &value : values)
    {
        report << comma << json_string(value);
        comma = ",";
    }

    report << ']';
}

ContentReport write_content_report(const fs::path &output, const dh::ResolvedContentPolicy &selection,
                                   const dh::build::Identity &identity, const dh::ExpectedPackages &expected,
                                   const StageInventory &inventory, const dh::PackageReasons &selected,
                                   const dh::PackageComparison &comparison, bool complete)
{
    namespace content = dh::content;
    const auto status = complete ? "complete" : "incomplete";
    const auto &policy = selection.policy;
    const bool map_check = policy.unlisted_maps != content::Severity::Ignore;
    std::ostringstream report;
    report << "{\n\"schema\":1,\n\"mode\":\"enforcement\",\n\"status\":" << json_string(status)
           << ",\n\"identity\":" << dh::artifacts::identity_json(identity)
           << ",\n\"inventory\":\"inventory.json\",\n\"container\":"
           << (inventory.mode ? json_string(dh::unreal_detail::package_container_name(*inventory.mode))
                              : "null")
           << ",\n\"policy\":{\"name\":" << json_string(selection.name) << ','
           << json_string(content::editor_content_field) << ':'
           << json_string(content::severity_name(policy.editor_content)) << ','
           << json_string(content::restricted_content_field) << ':'
           << json_string(content::severity_name(policy.restricted_content));
    if (map_check)
    {
        report << ',' << json_string(content::unlisted_maps_field) << ':'
               << json_string(content::severity_name(policy.unlisted_maps));
    }

    write_sequence(report, content::restricted_paths_field, policy.restricted_paths);
    write_sequence(report, content::allowed_paths_field, policy.allowed_paths);
    report << '}';
    write_sequence(report, "selected_scenes", std::views::keys(selected));

    report << ",\n\"findings\":[";

    size_t count = 0;
    size_t editor = 0;
    size_t unlisted = 0;
    ContentReport result{};
    for (const auto &[id, evidence] : inventory.packages)
    {
        const auto findings = dh::unreal_content_findings(
            policy, id, map_check && dh::is_unlisted_map(id, evidence.package, selected));
        if (complete && comparison.unexpected.contains(id) &&
            content::decision(findings) == content::Severity::Report)
        {
            result.explained.insert(id);
        }

        for (const auto &finding : findings)
        {
            report << (count == 0 ? "" : ",") << "\n{\"package_id\":" << json_string(id)
                   << ",\"kind\":" << json_string(content::finding_kind_name(finding.kind))
                   << ",\"matched_path\":" << json_string(finding.path)
                   << ",\"reason\":" << json_string(finding.reason)
                   << ",\"severity\":" << json_string(content::severity_name(finding.severity))
                   << ",\"expected\":" << (expected.contains(id) ? "true" : "false") << ",\"evidence\":";
            write_observed_evidence(report, evidence);
            report << '}';
            ++count;
            editor += finding.kind == content::FindingKind::EditorContent;
            unlisted += finding.kind == content::FindingKind::UnlistedMaps;
            result.blocked += finding.severity == content::Severity::Block;
            result.qualification.warnings += finding.severity == content::Severity::Report;
        }
    }

    report << "],\n\"counts\":{\"packages_scanned\":" << inventory.packages.size()
           << ",\"editor_content\":" << editor << ",\"restricted_content\":" << count - editor - unlisted;
    if (map_check)
    {
        report << ',' << json_string(content::unlisted_maps_field) << ':' << unlisted;
    }

    report << ",\"findings\":" << count << ",\"warnings\":" << result.qualification.warnings
           << ",\"blocking\":" << result.blocked << '}';
    const auto decision = result.blocked ? "blocked"
                          : !complete    ? "undetermined"
                          : count        ? "warnings"
                                         : "clean";
    report << ",\n\"decision\":" << json_string(decision);
    write_sequence(report, "explained_unexpected", result.explained);
    report << "\n}\n";
    const auto document = report.str();
    write_evidence(output / content_report_filename, document);
    result.qualification.report_sha256 = dh::artifacts::sha256(document);
    result.qualification.explained_unexpected = result.explained.size();
    std::cout << "Content policy @" << selection.name << " (" << status << ", " << decision << "): " << count
              << " finding(s) across " << inventory.packages.size() << " observed package(s). See "
              << content_report_filename << ".\n";
    return result;
}

void write_inventory(const fs::path &output, const SelectedPackageBuild &build,
                     const dh::build::Identity &identity, const fs::path &boot_executable,
                     const dh::ExpectedPackages &expected, const StageInventory &inventory,
                     const dh::PackageComparison &comparison, std::string_view status,
                     std::optional<bool> booted, const std::vector<std::string> &errors,
                     const std::optional<std::string> &name, dh::PackageContainer requested,
                     const std::optional<ContentReport> &policy,
                     const std::optional<dh::source_control::GitWorkspace> &workspace)
{
    using dh::PackageContainer;
    const auto format = inventory.mode.value_or(requested);
    const auto config = dh::build::configuration_label(identity.configuration);
    std::ostringstream report;
    report << "{\n\"schema\":1,\n\"status\":" << json_string(status)
           << ",\n\"engine\":" << json_string(build.label) << ",\n\"mode\":"
           << json_string("Windows x64 / Win64 " + std::string(config) +
                          (format == PackageContainer::Pak       ? " legacy Pak"
                           : format == PackageContainer::IoStore ? " IoStore"
                                                                 : " project default"))
           << ",\n\"requested_container\":"
           << json_string(dh::unreal_detail::package_container_name(requested)) << ",\n\"container\":"
           << (inventory.mode ? json_string(dh::unreal_detail::package_container_name(*inventory.mode))
                              : "null")
           << ",\n\"role\":" << json_string(dh::build::role_name(identity.role))
           << ",\n\"configuration\":" << json_string(dh::build::configuration_name(identity.configuration))
           << ",\n\"platform\":" << json_string(dh::build::platform_name(identity.platform))
           << ",\n\"identity\":" << dh::artifacts::identity_json(identity);
    dh::unreal_detail::write_git_workspace(report, workspace);
    if (identity.target)
    {
        report << ",\n\"target\":" << json_string(*identity.target);
    }

    if (name)
    {
        report << ",\n\"name\":" << json_string(*name);
    }

    if (!boot_executable.empty())
    {
        report << ",\n\"boot_executable\":" << json_string(stage_path(boot_executable));
    }

    report << ",\n\"boot_verified\":" << (booted ? (*booted ? "true" : "false") : "null") << ",\n\"files\":{";
    std::string_view separator;
    for (const auto &[path, digest] : inventory.files)
    {
        report << separator << '\n'
               << json_string(utf8(dh::from_utf8(path).make_preferred())) << ':'
               << json_string(digest.sha256);
        separator = ",";
    }

    report << "},\n\"expected\":{";
    separator = "";
    for (const auto &[id, evidence] : expected)
    {
        report << separator << '\n'
               << json_string(id) << ":{\"reason\":" << json_string(evidence.reason) << ",\"evidence\":"
               << json_string(evidence.required ? "project/Saved/Reports/AssetRegistryStatePages"
                                                : "engine-startup.stdout.log")
               << ",\"required\":" << (evidence.required ? "true" : "false") << '}';
        separator = ",";
    }

    report << "},\n\"observed\":{";
    separator = "";
    for (const auto &[id, evidence] : inventory.packages)
    {
        report << separator << '\n' << json_string(id) << ':';
        write_observed_evidence(report, evidence);
        separator = ",";
    }

    report << '}';
    write_sequence(report, "missing", comparison.missing);
    write_sequence(report, "unexpected", comparison.unexpected);
    if (policy)
    {
        write_sequence(report, "explained_unexpected", policy->explained);
        write_sequence(report, "unexplained_unexpected",
                       comparison.unexpected | std::views::filter([&](const auto &id) {
                           return !policy->explained.contains(id);
                       }));
    }

    write_sequence(report, "errors", errors);
    report << "\n}\n";
    write_evidence(output / "inventory.json", report.str());
}

} // namespace

namespace dh
{
void validate_unreal_package_output(const fs::path &project, const fs::path &output)
{
    auto ancestor = fs::weakly_canonical(output);
    while (ancestor != ancestor.root_path())
    {
        if (fs::is_directory(ancestor))
        {
            for (const auto *name : project_inputs)
            {
                const auto input = project.parent_path() / name;
                if (fs::exists(input) && fs::equivalent(ancestor, input))
                {
                    throw std::runtime_error("Package output is inside a project input directory: " +
                                             input.string());
                }
            }
        }

        ancestor = ancestor.parent_path();
    }
}

} // namespace dh

namespace dh::unreal_detail
{
struct PackageProducts
{
    const UnrealTools &tools;
    const SelectedPackageBuild &build;
    const ResolvedBuild &variant;
    const ResolvedPackageOptions &options;
    const fs::path &source;
    const fs::path &output;
    const UnrealProcessContext &process;
    HostTarget host;
    PackageContainer requested;
    fs::path project = output / "project" / source.filename();
    fs::path stage = output / stage_directory;
    dh::ExpectedPackages expected{};
    StageInventory inventory{};
    dh::PackageReasons selected{};
    dh::PackageComparison comparison{};
    std::optional<bool> booted = options.boot ? std::optional(false) : std::nullopt;
    std::vector<std::string> errors{};
    fs::path boot_executable{};
    bool inventory_complete = false;

    void cook();
    void record_engine_startup();
    void inspect();
    void qualify_target(const fs::path &engine_root, build::Identity &identity, bool capture);
    void boot();
    bool ready(bool strict, const std::optional<ContentReport> &policy) const;
    void evaluate_policy(const build::Identity &identity, std::optional<ContentReport> &policy);
    artifacts::VerifiedProduct verify(build::Identity identity, std::optional<ContentReport> &policy,
                                      const std::optional<source_control::EngineImport> &engine_import,
                                      source_control::InspectProject inspect_project);
};

void PackageProducts::cook()
{
    if (options.scenes.empty())
    {
        throw std::runtime_error("Selected packaging requires an explicit scene set");
    }

    std::string maps;
    for (const auto &scene : options.scenes)
    {
        dh::require_unreal_game_map(scene.asset_id);

        maps += maps.empty() ? "" : "+";
        maps += scene.asset_id;
    }

    selected = dh::selected_package_roots(options);
    prepare_package_project(source, project, options);
    if (fs::is_directory(project.parent_path() / "Source"))
    {
        invoke_uat(tools, output, "build-editor",
                   {"BuildTarget", "-target=Editor", "-project=" + utf8(project), "-notools", "-unattended",
                    "-nop4"},
                   process);
    }

    const auto project_list =
        list_cook(tools, project, output, "source-cook-list", maps, true, build.cook_instigators, process);
    dh::cook_list_packages(project_list, selected);
    const auto source_graph = read_source_graph(project);
    expected = dh::expected_packages(source_graph, selected, {});
    require_supported_dependencies(source_graph, expected);
    record_engine_startup();

    auto args = package_variant_arguments(variant, host, project, stage);
    args.insert(args.end(),
                {"-unrealexe=" + utf8(tools.editor), "-map=" + maps, "-SkipCookingEditorContent"});
    if (requested != PackageContainer::ProjectDefault)
    {
        args.emplace_back(requested == PackageContainer::IoStore ? "-iostore" : "-skipiostore");
    }

    invoke_uat(tools, output, "uat", std::move(args), process);
}

void PackageProducts::inspect()
{
    const auto project_name = utf8(source.stem());
    try
    {
        inspect_stage(tools, output, stage, project_name, build, requested, inventory, process);
    }
    catch (const std::exception &e)
    {
        errors.emplace_back(e.what());
    }

    const auto observed_ids = std::views::keys(inventory.packages);
    comparison = dh::compare_packages(expected, {observed_ids.begin(), observed_ids.end()});
    for (const auto &scene : options.scenes)
    {
        const auto id = dh::package_id(scene.asset_id);
        const auto found = inventory.packages.find(id);
        if (found != inventory.packages.end() && !found->second.package.map)
        {
            errors.emplace_back("Selected package is not a map: " + id);
        }
    }

    inventory_complete = errors.empty() && comparison.missing.empty();
}

void PackageProducts::qualify_target(const fs::path &engine_root, build::Identity &identity, bool capture)
{
    if (errors.empty())
    {
        const bool require_target_evidence =
            supports_io_store(build) || variant.specification.target || (capture && identity.target);
        try
        {
            const auto observed = staged_target(engine_root, project, identity, inventory,
                                                variant.specification.target.has_value(), build);
            if (require_target_evidence && (!observed || (identity.target && observed != identity.target)))
            {
                errors.emplace_back(
                    "Staged executable and target receipt do not match the qualified package identity");
            }

            if (observed && !variant.specification.target)
            {
                identity.target = observed;
            }
        }
        catch (const std::exception &error)
        {
            if (require_target_evidence)
            {
                errors.emplace_back(error.what());
            }
        }
    }
}

void PackageProducts::boot()
{
    if (options.boot && (!variant.specification.target || errors.empty()))
    {
        try
        {
            const auto game = staged_game(stage, source, variant);
            require_plain_path(game.executable);
            if (!fs::is_regular_file(game.executable) || fs::file_size(game.executable) == 0)
            {
                throw std::runtime_error("Missing staged game executable: " + utf8(game.executable));
            }

            boot_executable = game.executable.lexically_relative(stage);
            const auto log = output / "boot.game.log";
            const auto user_dir = output / "boot-user";
            create_fresh_directory(user_dir);
            std::vector<std::string> boot_args{"-nullrhi",
                                               "-nosound",
                                               "-NoSplash",
                                               "-unattended",
                                               "-stdout",
                                               "-FullStdOutLogOutput",
                                               "-abslog=" + utf8(log),
                                               "-UserDir=" + utf8(user_dir),
                                               "-seconds=5"};
            if (build.boot_shader_model == NullRhiShaderModel::SM5)
            {
                boot_args.emplace_back("-sm5");
            }

            if (game.project_argument)
            {
                boot_args.insert(boot_args.begin(), *game.project_argument);
            }

            invoke(output, "boot", game.executable, boot_args, process, 120000);
            booted = dh::package_booted(read_evidence(log), options.boot->asset_id);
            if (!*booted)
            {
                errors.emplace_back("Packaged game did not boot " + options.boot->asset_id);
            }
        }
        catch (const std::exception &e)
        {
            errors.emplace_back(e.what());
        }
    }
}

void PackageProducts::record_engine_startup()
{
    const auto baseline = output / "engine-startup/EngineStartup.uproject";
    create_fresh_directory(baseline.parent_path());
    write_evidence(baseline, build.startup_project);
    const auto startup_list = list_cook(tools, baseline, output, "engine-startup", "/Engine/Maps/Entry",
                                        false, build.cook_instigators, process);
    for (auto &[id, evidence] : dh::cook_list_packages(
             startup_list, {{"/engine/maps/entry", "Installed BaseEngine.ini ServerDefaultMap"}}))
    {
        if (id.starts_with("/engine/"))
        {
            evidence.required = false;
            expected.try_emplace(id, std::move(evidence));
        }
    }
}

bool PackageProducts::ready(bool strict, const std::optional<ContentReport> &policy) const
{
    return errors.empty() && comparison.missing.empty() &&
           (!strict || (policy ? comparison.verified(policy->explained) : comparison.verified()));
}

void PackageProducts::evaluate_policy(const build::Identity &identity, std::optional<ContentReport> &policy)
{
    if (!options.content_policy)
    {
        return;
    }

    try
    {
        policy = write_content_report(output, *options.content_policy, identity, expected, inventory,
                                      selected, comparison, inventory_complete);
    }
    catch (const std::exception &error)
    {
        errors.emplace_back(error.what());
        return;
    }

    if (policy->blocked)
    {
        errors.emplace_back("Content policy @" + options.content_policy->name + " blocked with " +
                            std::to_string(policy->blocked) + " finding(s). See content-report.json.");
    }
}

artifacts::VerifiedProduct PackageProducts::verify(
    build::Identity identity, std::optional<ContentReport> &policy,
    const std::optional<source_control::EngineImport> &engine_import,
    source_control::InspectProject inspect_project)
{
    if (const auto snapshot = package_snapshot(options);
        snapshot && inspect_project({source}).perforce != snapshot)
    {
        throw std::runtime_error("Perforce project source changed during package verification");
    }

    const bool legacy_schema1 = *inventory.mode == PackageContainer::Pak && &build != &source_package_build &&
                                !variant.specification.target &&
                                identity.configuration == build::BuildConfiguration::Development;
    const auto qualified_engine = qualified_unreal_identity(build.build);
    return StrictPackageVerification::product(
        source, stage, std::move(identity), std::move(inventory.files), options,
        qualified_engine.source_revision.hex.empty() ? std::to_string(qualified_engine.changelist)
                                                     : std::string(qualified_engine.source_revision.hex),
        *inventory.mode, legacy_schema1 && !policy && !options.source_proof && !engine_import,
        policy ? std::optional(std::move(policy->qualification)) : std::nullopt, engine_import,
        qualified_engine.changelist);
}

engine::CompletedOperation package_selected(const UnrealTools &selected_tools, HostTarget target,
                                            const ResolvedBuild &variant,
                                            const ResolvedPackageOptions &options, const fs::path &source,
                                            const fs::path &output,
                                            std::optional<dh::artifacts::VerifiedProduct> *verified,
                                            const UnrealProcessContext &process)
{
    const auto &engine_root = selected_tools.root;
    std::optional<dh::source_control::EngineImport> engine_import;
    const auto *build =
        selected_package_build(engine_root, target, &engine_import, selected_tools.engine_source);
    const auto requested =
        require_selected_build(build != nullptr, build && supports_io_store(*build), options);
    const auto tools = locate(engine_root, target);
    dh::validate_unreal_package_output(source, output);
    create_fresh_directory(output);
    PackageProducts products{tools, *build, variant, options, source, output, process, target, requested};
    const bool strict = options.strict.value_or(false);
    std::optional<ContentReport> policy;
    auto identity = variant.identity(unreal_provider);
    identity.engine_build = build->label;
    const auto write_report = [&](std::string_view status) {
        write_inventory(output, *build, identity, products.boot_executable, products.expected,
                        products.inventory, products.comparison, status, products.booted, products.errors,
                        options.name, requested, policy, selected_tools.git_workspace);
    };
    try
    {
        products.cook();
    }
    catch (const std::exception &error)
    {
        products.errors.emplace_back(error.what());
        products.evaluate_policy(identity, policy);
        write_report("failed");
        return {1, {}, error.what()};
    }

    products.inspect();
    products.qualify_target(engine_root, identity, strict && verified);
    products.boot();

    products.evaluate_policy(identity, policy);
    const bool ok = products.ready(strict, policy);
    write_report(ok ? (strict ? "verified" : "selection-checked") : "failed");
    if (ok && strict && verified)
    {
        verified->emplace(
            products.verify(std::move(identity), policy, engine_import, selected_tools.project_source));
    }

    return {0, engine::package_evidence(ok, products.stage, strict)};
}
} // namespace dh::unreal_detail
#endif
