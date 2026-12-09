#include "unreal.hpp"
#include "unreal_detail.hpp"
#ifdef _WIN32
#include "paths.hpp"
#include <algorithm>
#include <cwctype>
#include <fstream>
#include <iomanip>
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

constexpr const char *project_inputs[]{"Config",    "Content", "Source",       "Plugins",  "Build",
                                       "Platforms", "Shaders", "Localization", "Binaries", "Restricted"};

struct BuildFingerprint
{
    std::string_view path, sha256;
};

struct SelectedPackageBuild
{
    std::string_view label;
    std::span<const BuildFingerprint> fingerprints;
    std::string_view startup_project;
};

constexpr BuildFingerprint ue58_files[] = {
    {"Build/Build.version", "80a6af0f427f373b43a1c373082acf2b3de07305d215a67c27f18272e6dff24f"},
    {"Build/InstalledBuild.txt", "2510df0682bbf178ebe0ab81da5f36b2d2bfdc19d8cd562466de649669e70393"},
    {"Binaries/Win64/UnrealEditor.modules",
     "bbe466e4330f3fddea1120a9070a7402f5a9655404223f55c9e0d1d322568747"},
    {"Binaries/Win64/UnrealEditor-Cmd.exe",
     "02a0d0e50381ca631be0221486247ae8bfe37cd4ad59f52b64cbf391d612b8bb"},
    {"Binaries/Win64/UnrealEditor-UnrealEd.dll",
     "d108f8c61bb5d64af412bc823d9983f9abbfde6a0162bbf1a112702c702987a3"},
    {"Binaries/Win64/UnrealPak.exe", "5110d1d4c09db03d5983cd6bc8b1351a54dc1d2dbf128f62104caa0c0e02b3cf"},
    {"Binaries/DotNET/AutomationTool/AutomationTool.dll",
     "9361dd675a3c263f6e0a536da867b425116b6bbd6d5fd7f4342bf391bded9788"},
    {"Binaries/DotNET/AutomationTool/AutomationScripts/Scripts/net10.0/AutomationScripts.Automation.dll",
     "9fa2254f686132d65d30dcfdca8991885b45d6f37f6cef4dd5f8618bd9902705"},
    {"Config/BaseEngine.ini", "6ca4023652e67d6e2cda2a33bf1373f9fca45c738228654ea37c227d2438258c"},
};
constexpr BuildFingerprint ue59_preview2_files[] = {
    {"Build/Build.version", "0ab42f15715d94b4953a167ec21dbe99d6e07b39133d7b7a33a3613bbab65aea"},
    {"Build/InstalledBuild.txt", "09d4639f6caf23345877d7d36016ad256e1c5ced484d4eccf2ba0446d365c1b8"},
    {"Binaries/Win64/UnrealEditor.modules",
     "cc245c79be22b26ce2594cab75aa8f38770b98e8fe52e17ae7fcb71fdd5d12b6"},
    {"Binaries/Win64/UnrealEditor-Cmd.exe",
     "af34d636b6a0cbcb91d0f826b56d28c51b3b6e9ebe6ed18546df52bc40fee511"},
    {"Binaries/Win64/UnrealEditor-UnrealEd.dll",
     "d024c51b26f570bba52769d7de566efc3a49230788f98b079e28823599e168eb"},
    {"Binaries/Win64/UnrealPak.exe", "d1aff7a75d4680758315abff758472012621073694b01da4e17e48a994796400"},
    {"Binaries/DotNET/AutomationTool/AutomationTool.dll",
     "2a1fba673a9f2a09e086530813e4246d97b5a91159ac13dbbace90f7d61a8ea7"},
    {"Binaries/DotNET/AutomationTool/AutomationScripts/Scripts/net10.0/AutomationScripts.Automation.dll",
     "b7d4d95f9c45d8a66466aac5f6783124d593302c20a9f4737bebc53146a2957a"},
    {"Config/BaseEngine.ini", "ffb9505b9dc54e385b3801955fa365ec05f43b82c50d036b1abb08c1b1ceff1a"},
    {"Plugins/FX/Cascade/Cascade.uplugin",
     "66a64a95685992556d005b0fa67e4acd3d7a3db2526bfdde824eac4b7b272361"},
    {"Plugins/FX/Cascade/Binaries/Win64/UnrealEditor.modules",
     "a4ed689375e18ec918e1a4aee3fc1bda0b116546818668035400843ce41c95c0"},
    {"Plugins/FX/Cascade/Binaries/Win64/UnrealEditor-CascadeEditor.dll",
     "c327bc9d203e91e735d1d01e8a57cc7a0df7a3cc2b9361146770675747e3fbad"},
    {"Plugins/FX/Cascade/Binaries/Win64/UnrealEditor-CascadeRuntime.dll",
     "ff7f8457603d0aded88e96ee70537ee00202f027cc59350cea0f2e2e0751202b"},
    {"Plugins/FX/Cascade/Binaries/Win64/UnrealEditor-CascadeVertexFactories.dll",
     "1e2c13a12d8bbd88b9be7f4e5deb4641cc1a4bbc5d83fc915f4d1ee594843fc1"},
};

constexpr SelectedPackageBuild qualified_builds[] = {
    {"Epic Launcher Unreal 5.8.4 CL 58902052 / BuildId 55116800", ue58_files,
     R"({"FileVersion":3,"DisableEnginePluginsByDefault":true})"},
    // The Preview 2 renderer imports GPU particle settings from Cascade.
    {"Epic Launcher Unreal 5.9.0 Preview 2 CL 60738873 / BuildId 60738873", ue59_preview2_files,
     R"({"FileVersion":3,"DisableEnginePluginsByDefault":true,"Plugins":[{"Name":"Cascade","Enabled":true}]})"},
};

const SelectedPackageBuild *selected_package_build(const fs::path &root, dh::HostTarget target)
{
#if defined(_M_X64)
    if (!root.empty() && target == dh::HostTarget::Windows)
    {
        for (const auto &build : qualified_builds)
        {
            try
            {
                if (std::ranges::all_of(build.fingerprints, [&](const auto &file) {
                        return dh::artifacts::measure(root / "Engine" / file.path).sha256 == file.sha256;
                    }))
                {
                    return &build;
                }
            }
            catch (const std::runtime_error &)
            {
                // An unreadable fingerprint cannot identify this build.
            }
        }
    }
#else
    (void)root;
    (void)target;
#endif

    return nullptr;
}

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
            const std::vector<std::string> &args, unsigned timeout_ms = 0)
{
    std::string receipt = "{\"cwd\":" + json_string(utf8(output)) + ",\"argv\":[" + json_string(utf8(exe));
    for (const auto &arg : args)
    {
        receipt += "," + json_string(arg);
    }

    write_evidence(output / (name + ".argv.json"), receipt + "]}\n");
    const auto status = launch(exe, args, output / (name + ".stdout.log"), timeout_ms);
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
                std::vector<std::string> args)
{
    const auto saved = output / (name + "-saved");
    const auto logs = output / (name + "-logs");
    create_fresh_directory(saved);
    create_fresh_directory(logs);
    args.insert(args.begin(), {utf8(tools.automation), "-WaitForUATMutex",
                               "uebp_LOCAL_ROOT=" + utf8(tools.root), "uebp_EngineSavedFolder=" + utf8(saved),
                               "uebp_LogFolder=" + utf8(logs), "uebp_FinalLogFolder=" + utf8(logs)});
    invoke(output, name, tools.dotnet, args);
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
                      const std::string &name, const std::string &maps, bool dump_graph)
{
    std::vector<std::string> args{utf8(project),
                                  "-run=Cook",
                                  "-CookList",
                                  "-CookShowInstigators",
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

    invoke(output, name, tools.editor, args);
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
    std::map<std::string, dh::artifacts::FileEvidence, std::less<>> files;
};

void inspect_stage(const dh::UnrealTools &tools, const fs::path &output, const fs::path &stage,
                   std::string_view project, StageInventory &inventory)
{
    const auto pak_tool = tools.root / "Engine/Binaries/Win64/UnrealPak.exe";
    std::set<fs::path> paks;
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
        if (ext == L".utoc" || ext == L".ucas" || ext == L".umap" || ext == L".uasset" || ext == L".uexp" ||
            ext == L".ubulk" || ext == L".uptnl")
        {
            throw std::runtime_error("Unsupported loose package or IoStore evidence: " + path.string());
        }

        inventory.files.emplace(stage_path(path.lexically_relative(stage)), dh::artifacts::measure(path));
        if (ext == L".pak")
        {
            paks.insert(path);
        }
    }

    if (paks.empty())
    {
        throw std::runtime_error("No staged Pak archive");
    }

    size_t index = 0;
    for (const auto &path : paks)
    {
        const auto name = "pak-" + std::to_string(index++);
        const auto listing = name + ".stdout.log";
        invoke(output, name, pak_tool, {utf8(path), "-List"}, 120000);
        const auto entries = dh::parse_pak_listing(read_evidence(output / listing), project);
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
}

void write_inventory(const fs::path &output, const SelectedPackageBuild &build,
                     const dh::ExpectedPackages &expected, const StageInventory &inventory,
                     const dh::PackageComparison &comparison, std::string_view status,
                     std::optional<bool> booted, const std::vector<std::string> &errors)
{
    std::ostringstream report;
    report << "{\n\"schema\":1,\n\"status\":" << json_string(status)
           << ",\n\"engine\":" << json_string(build.label)
           << ",\n\"mode\":\"Windows x64 / Win64 Development legacy Pak\",\n\"boot_verified\":"
           << (booted ? (*booted ? "true" : "false") : "null") << ",\n\"files\":{";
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
        report << separator << '\n'
               << json_string(id) << ":{\"archive\":" << json_string(evidence.archive)
               << ",\"entry\":" << json_string(evidence.package.entry)
               << ",\"listing\":" << json_string(evidence.listing) << '}';
        separator = ",";
    }

    auto sequence = [&](std::string_view field, const auto &values) {
        report << ",\n" << json_string(field) << ":[";
        std::string_view comma;
        for (const auto &value : values)
        {
            report << comma << json_string(value);
            comma = ",";
        }

        report << ']';
    };
    report << '}';
    sequence("missing", comparison.missing);
    sequence("unexpected", comparison.unexpected);
    sequence("errors", errors);
    report << "\n}\n";
    write_evidence(output / "inventory.json", report.str());
}

} // namespace

namespace dh
{
EngineAdapter unreal_package_adapter(const fs::path &root, HostTarget target)
{
    if (selected_package_build(root, target))
    {
        try
        {
            locate(root, target);
            static constexpr Capability capabilities[]{
                Capability::EditorBuild,           Capability::AssetValidation,
                Capability::AutomationTests,       Capability::DevelopmentPackage,
                Capability::PackageSceneSelection, Capability::PackageBootScene,
                Capability::StrictPackage};
            return {unreal_provider, capabilities};
        }
        catch (const std::runtime_error &)
        {
            // Missing or unreadable tools leave the base capabilities available.
        }
    }

    return unreal_adapter;
}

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
int package_selected(const fs::path &engine_root, HostTarget target, const ResolvedPackageOptions &options,
                     const fs::path &source, const fs::path &output,
                     std::optional<dh::artifacts::VerifiedProduct> *verified)
{
    const auto *build = selected_package_build(engine_root, target);
    if (!build)
    {
        throw std::invalid_argument("Unreal selected packaging requires a qualified installation and mode");
    }

    const auto tools = locate(engine_root, target);
    dh::validate_unreal_package_output(source, output);
    create_fresh_directory(output);
    dh::ExpectedPackages expected;
    StageInventory inventory;
    dh::PackageComparison comparison;
    const bool strict = options.strict.value_or(false);
    std::optional<bool> booted = options.boot ? std::optional(false) : std::nullopt;
    std::vector<std::string> errors;
    const auto stage = output / "stage";
    try
    {
        if (options.scenes.empty())
        {
            throw std::runtime_error("Selected packaging requires an explicit scene set");
        }

        std::string maps;
        for (const auto &scene : options.scenes)
        {
            if (!dh::package_id(scene.asset_id).starts_with("/game/"))
            {
                throw std::runtime_error("Selected Unreal scene must be a /Game map: " + scene.asset_id);
            }

            if (!maps.empty())
            {
                maps += '+';
            }

            maps += scene.asset_id;
        }

        const auto project = output / "project" / source.filename();
        prepare_package_project(source, project, options);
        if (fs::is_directory(project.parent_path() / "Source"))
        {
            invoke_uat(tools, output, "build-editor",
                       {"BuildTarget", "-target=Editor", "-project=" + utf8(project), "-notools",
                        "-unattended", "-nop4"});
        }

        const auto project_list = list_cook(tools, project, output, "source-cook-list", maps, true);
        const auto roots = dh::selected_package_roots(options);
        dh::cook_list_packages(project_list, roots);
        const auto source_graph = read_source_graph(project);
        expected = dh::expected_packages(source_graph, roots, {});
        require_supported_dependencies(source_graph, expected);
        const auto baseline = output / "engine-startup/EngineStartup.uproject";
        create_fresh_directory(baseline.parent_path());
        write_evidence(baseline, build->startup_project);
        const auto startup_list =
            list_cook(tools, baseline, output, "engine-startup", "/Engine/Maps/Entry", false);
        for (auto &[id, evidence] : dh::cook_list_packages(
                 startup_list, {{"/engine/maps/entry", "Installed BaseEngine.ini ServerDefaultMap"}}))
        {
            if (id.starts_with("/engine/"))
            {
                evidence.required = false;
                expected.try_emplace(id, std::move(evidence));
            }
        }

        invoke_uat(tools, output, "uat",
                   {"BuildCookRun", "-project=" + utf8(project), "-noP4", "-unattended", "-platform=Win64",
                    "-clientconfig=Development", "-build", "-unrealexe=" + utf8(tools.editor), "-cook",
                    "-map=" + maps, "-stage", "-pak", "-skipiostore", "-package", "-SkipCookingEditorContent",
                    "-stagingdirectory=" + utf8(stage)});
    }
    catch (const std::exception &e)
    {
        errors.emplace_back(e.what());
        write_inventory(output, *build, expected, inventory, comparison, "failed", booted, errors);
        return 1;
    }

    const auto project_name = utf8(source.stem());
    try
    {
        inspect_stage(tools, output, stage, project_name, inventory);
        std::set<std::string> ids;
        for (const auto &[id, evidence] : inventory.packages)
        {
            ids.insert(id);
        }

        comparison = dh::compare_packages(expected, ids);
        for (const auto &scene : options.scenes)
        {
            const auto id = dh::package_id(scene.asset_id);
            const auto found = inventory.packages.find(id);
            if (found != inventory.packages.end() && !found->second.package.map)
            {
                errors.emplace_back("Selected package is not a map: " + id);
            }
        }
    }
    catch (const std::exception &e)
    {
        errors.emplace_back(e.what());
    }

    if (options.boot)
    {
        try
        {
            const auto game =
                stage / "Windows" / source.stem() / "Binaries/Win64" / dh::from_utf8(project_name + ".exe");
            require_plain_path(game);
            const auto log = output / "boot.game.log";
            const auto user_dir = output / "boot-user";
            create_fresh_directory(user_dir);
            invoke(output, "boot", game,
                   {"-nullrhi", "-nosound", "-NoSplash", "-unattended", "-stdout", "-FullStdOutLogOutput",
                    "-abslog=" + utf8(log), "-UserDir=" + utf8(user_dir), "-seconds=5"},
                   120000);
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

    const bool ok = errors.empty() && comparison.missing.empty() && (!strict || comparison.verified());
    write_inventory(output, *build, expected, inventory, comparison,
                    ok ? (strict ? "verified" : "selection-checked") : "failed", booted, errors);
    if (ok && strict && verified)
    {
        verified->emplace(dh::artifacts::VerifiedProduct{"unreal-win64-development-legacy-pak", stage,
                                                         std::move(inventory.files)});
    }

    return ok ? 0 : 1;
}
} // namespace dh::unreal_detail
#endif
