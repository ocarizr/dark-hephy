#include "darkhephy/unreal/unreal.hpp"
#include "darkhephy/unreal/unreal_environment.hpp"
#include "unreal_detail.hpp"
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

constexpr auto stage_directory = "stage";
constexpr auto windows_game_stage = "Windows";
constexpr auto staged_binaries_directory = "Binaries/Win64";
constexpr auto stock_game_target = "UnrealGame";
constexpr const char *project_inputs[]{"Config",    "Content", "Source",       "Plugins",  "Build",
                                       "Platforms", "Shaders", "Localization", "Binaries", "Restricted"};

struct BuildFingerprint
{
    std::string_view path, sha256;
};

enum class NullRhiShaderModel
{
    EngineDefault,
    SM5,
};

struct SelectedPackageBuild
{
    dh::QualifiedUnrealBuild build;
    std::string_view label;
    std::span<const BuildFingerprint> fingerprints;
    std::string_view startup_project;
    std::string_view cook_instigators = "-CookShowInstigators";
    NullRhiShaderModel boot_shader_model = NullRhiShaderModel::EngineDefault;
    dh::PakListingFormat pak_listing = dh::PakListingFormat::QuotedMount;
};

constexpr BuildFingerprint ue53_files[] = {
    {"Build/Build.version", "27e6ea4545cf8e892963a0487cf1cd62ce47deff5e62cd4ffa4dbe921fd92a70"},
    {"Build/InstalledBuild.txt", "daa40c6002c6ba9c529a519ecc8c25b8762c3d0eaabedede0c691f811897a28c"},
    {"Binaries/Win64/UnrealEditor.modules",
     "1788ca4d63b00e14410f5bab92fce77b83b6249fda733d602c483fe3727b1ccc"},
    {"Binaries/Win64/UnrealEditor-Cmd.exe",
     "cc54a02507bd7ea202e0db9e2d34df7608a2c9d6a6a83ed98790f33e3f747dcb"},
    {"Binaries/Win64/UnrealEditor-UnrealEd.dll",
     "36dfb1581c982d2121704f669fdecb285f06cb92d99b23b8f8b9cba51e4bb8ae"},
    {"Binaries/Win64/UnrealPak.exe", "0b9c7ddb8b30a8c286de268551129503575fc609bc2b8e60e15db2e86f4ae2b7"},
    {"Binaries/DotNET/AutomationTool/AutomationTool.dll",
     "7615379ab467e11f7256b88457b5c6bdc724a8adaafa2b899f37e25dbb5c4619"},
    {"Binaries/DotNET/AutomationTool/AutomationScripts/Scripts/AutomationScripts.Automation.dll",
     "27440566af617440d974e621c534f2c37c6ada28333e8a77ac49471ab1b1438b"},
    {"Config/BaseEngine.ini", "12ee4052855f464b598edb4159fdbfda8b79beaf5011f8f036277d20064ed178"},
    {"Binaries/ThirdParty/DotNet/6.0.302/windows/dotnet.exe",
     "c2d358953b14c2364f414b5889fc4dca4f57a259ff9c13573517554bda0ddc2d"},
};

constexpr BuildFingerprint ue54_files[] = {
    {"Build/Build.version", "50e44c92eff2ba7efdcce2877828662395e7d5f0344182421e43aac9870a063a"},
    {"Build/InstalledBuild.txt", "fa0c454037ee1cd00daf0f95ed5f47b158dc046b327712c83860e65e88abc0b3"},
    {"Binaries/Win64/UnrealEditor.modules",
     "8a8ce4fbc6e652710428148058817206a3174c35d4f04db0c53b1d1c76c3ad21"},
    {"Binaries/Win64/UnrealEditor-Cmd.exe",
     "194fdf9ac024b6b28c7ce694cbc37dc237da8b703f1ca251d55eeeacb8c602df"},
    {"Binaries/Win64/UnrealEditor-UnrealEd.dll",
     "03246bddd102545ab3410116ee9587ad66f3a4870d9b6271cbc8508085046b90"},
    {"Binaries/Win64/UnrealPak.exe", "235b6fcfd8739584cfc157a34c7560be2dd325165a4a92c603168f7d4b8b44a7"},
    {"Binaries/DotNET/AutomationTool/AutomationTool.dll",
     "e3732678b9ccc6bf6d84ee84d1607810e5abe7612d69434ad364fa32fc5c1ace"},
    {"Binaries/DotNET/AutomationTool/AutomationScripts/Scripts/AutomationScripts.Automation.dll",
     "5a7fb240eff98ea36d5f7a468e37737f2a98c3277bd8255c6a76c4846d4dfea2"},
    {"Config/BaseEngine.ini", "d984a745d6844803645ed9e299c1b2393f0746265f220b1b659a815bc68e535d"},
    {"Binaries/ThirdParty/DotNet/6.0.302/windows/dotnet.exe",
     "6db87f879e2f308d3214618b6db903078c8a370e7e6d0ac110052d893c8ef804"},
};

constexpr BuildFingerprint ue55_files[] = {
    {"Build/Build.version", "3b9d87bf932467ab273bf5ece34804dcc8b0a2732347fe45a98e77b8907b89a5"},
    {"Build/InstalledBuild.txt", "548ac784cbfc17c6ca5ffdcac91d685f8ec76805eb1087d1aef1e772abb0e7c7"},
    {"Binaries/Win64/UnrealEditor.modules",
     "cf1f9837a71f56e62ebab3640a1b779064487eae5508989a7fe7b15408fa453f"},
    {"Binaries/Win64/UnrealEditor-Cmd.exe",
     "a372484dac4e2fce2aced9e551b99248c1bc54aa3c70c0748ac89f356e22d22c"},
    {"Binaries/Win64/UnrealEditor-UnrealEd.dll",
     "2525079674788a6f08194f227fa8a6e93ed19391d89ed77efa67657f3daa6715"},
    {"Binaries/Win64/UnrealPak.exe", "ccf4d7f90ce9c162cf0fa5392a37d50d2c357d2ce22692c3bd2085c65deec914"},
    {"Binaries/DotNET/AutomationTool/AutomationTool.dll",
     "be57e0f8c65c91d4d058bc1fb215012d5bfe4dd6cde8c58fc800d5c5d850bab1"},
    {"Binaries/DotNET/AutomationTool/AutomationScripts/Scripts/AutomationScripts.Automation.dll",
     "dfd6b2c67b81b610a8975ef330c3124ce6cd5b1c335b4c7f77eed9731009abb7"},
    {"Config/BaseEngine.ini", "f807bacaf78d4abc98cd9036f492d4874594158426c87f119a069ac8a926f30e"},
    {"Binaries/ThirdParty/DotNet/8.0.300/win-x64/dotnet.exe",
     "dcdeee631cca6bb258668122cfc0749b936373f17a7a529f1c63564529edfc65"},
};

constexpr BuildFingerprint ue56_files[] = {
    {"Build/Build.version", "b6a16a262d0136d1812f134ebd83e81138546dcc705f5f088a96702c970d24a0"},
    {"Build/InstalledBuild.txt", "c6ce44517dbd2efaf82d6e71b627ede2ec6aa56ed0ad5925497a97dd774795e8"},
    {"Binaries/Win64/UnrealEditor.modules",
     "ad4b676d492a4b4775b91bd86cf7f0ce0a599f5e95a466434831890f75379a5d"},
    {"Binaries/Win64/UnrealEditor-Cmd.exe",
     "d74d195246b64ea169353c4d3e49cfbdc9a5178a8550ba93c0999cdf06209a16"},
    {"Binaries/Win64/UnrealEditor-UnrealEd.dll",
     "1c15460080c35c3d076991d2b4037ddcacb2fbaaaaa8f29f8cba27a225e64acd"},
    {"Binaries/Win64/UnrealPak.exe", "3353d4796e7b4bec217da6e086b597bd83624379c2b1fa4696625716eaa4aa97"},
    {"Binaries/DotNET/AutomationTool/AutomationTool.dll",
     "29eea719ddbfeede85d08112aa101f401aa0acd6a9b9c84f92d38b919b37bf5f"},
    {"Binaries/DotNET/AutomationTool/AutomationScripts/Scripts/AutomationScripts.Automation.dll",
     "752ea20287ba3e11a56531861b7ae140c8de0c890c3774d26acff943e8664cac"},
    {"Config/BaseEngine.ini", "14530df59b8b1105e4fd6bd5bc9e72ffd410b2b3df54982687f78e6f476c9cfe"},
    {"Binaries/ThirdParty/DotNet/8.0.300/win-x64/dotnet.exe",
     "6fc9640a2d24a2b5d6be71c1858abe3b4fd74a8bacb25519bcfab28609a9c275"},
};

constexpr BuildFingerprint ue57_files[] = {
    {"Build/Build.version", "f4acff8af146d5d02f7618a4e988724d70f3b720c70e68d090bb90a240ae51f6"},
    {"Build/InstalledBuild.txt", "54c76dab44960cadb4719b2b0e59a32ff3a768ac199663b4de40a0c75dce781d"},
    {"Binaries/Win64/UnrealEditor.modules",
     "8a651e8d046577c7d09b395f391db9f75db72be4c8e0d68f5c13b2ee0f751c99"},
    {"Binaries/Win64/UnrealEditor-Cmd.exe",
     "ecce9996191f7f7e69b3d104eecdd0e678ae69176fdccd79828c3e75a0654d6d"},
    {"Binaries/Win64/UnrealEditor-UnrealEd.dll",
     "6fe6361240d9d3e37ade3d64827e90788bfa439c15b1b662d32b442a52273aae"},
    {"Binaries/Win64/UnrealPak.exe", "d705fdc68af7887a5dc8d9581f7fd23cbfbf6fc7dcd9cdaa01420782c0b4fac5"},
    {"Binaries/DotNET/AutomationTool/AutomationTool.dll",
     "617e7764756bf1d9e287d135dd962db0816b9eaae7a5c1cc882147c5b31d3a08"},
    {"Binaries/DotNET/AutomationTool/AutomationScripts/Scripts/AutomationScripts.Automation.dll",
     "4e270ff1bf5f51153aca628409cb01570222433cc9a1841bfdc56296809d0706"},
    {"Config/BaseEngine.ini", "fb99075eb7fe45dad715ab5bfb8e5877bd2510a1df4cda60166ae927e4ee726c"},
    {"Binaries/ThirdParty/DotNet/8.0.412/win-x64/dotnet.exe",
     "ccaf277bee406427fd8d1dfc5d106b6762e21aacc4fec3273308190a2d2533da"},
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
constexpr BuildFingerprint ue59_files[] = {
    {"Build/Build.version", "1965dacf6d9f44b2d72e594db5dbc3441625f7a8a0ec996ffca9ca4e90bae624"},
    {"Build/InstalledBuild.txt", "09d4639f6caf23345877d7d36016ad256e1c5ced484d4eccf2ba0446d365c1b8"},
    {"Binaries/Win64/UnrealEditor.modules",
     "78e2f2de667138f811f5568ba7935f365381aa679d4001f60981bf37a95ebb3a"},
    {"Binaries/Win64/UnrealEditor-Cmd.exe",
     "54813a1029d6cf72e4dbb5306511001a095297ad9ba9ed5a088969ec0320cd60"},
    {"Binaries/Win64/UnrealEditor-UnrealEd.dll",
     "2e045b99b7d20da65f7a3a94759452985287f56332326ce515078f936904b56b"},
    {"Binaries/Win64/UnrealPak.exe", "2ce7509ebfcfddc89647279869fb9cd865ee5aef7d1d8cda7afda3736db7c149"},
    {"Binaries/DotNET/AutomationTool/AutomationTool.dll",
     "3ce5db4d37dc6f6da615c7da2a2219d9dfbb0336e295827a5825e59ff696950e"},
    {"Binaries/DotNET/AutomationTool/AutomationScripts/Scripts/net10.0/AutomationScripts.Automation.dll",
     "2f2f73c4aed531894126f390d733f8d62cd332dcbc4805640082440d89731aaa"},
    {"Config/BaseEngine.ini", "6d72fbbe6b677c5a2b4da7ce8253e46edda246f41abb8b95b9265b170eb1b67a"},
    {"Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe",
     "b0c217202f18a60ae743f822612e5e6a618396260c2b76a2d5031267b056a6ef"},
    {"Plugins/FX/Cascade/Cascade.uplugin",
     "66a64a95685992556d005b0fa67e4acd3d7a3db2526bfdde824eac4b7b272361"},
    {"Plugins/FX/Cascade/Binaries/Win64/UnrealEditor-CascadeRuntime.dll",
     "ba03bb59ad9d9399b14f27cbe148b33aa8a508bd1728591bd3de21cb4dad58cf"},
    {"Plugins/FX/Cascade/Binaries/Win64/UnrealEditor-CascadeVertexFactories.dll",
     "77fb755f9349a92879b496a9af0cb0e22e63715d2c0ff6de5f03f035378e39a7"},
    {"Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll",
     "b79a091764bbcc3b86704419dffab3fb926637857e34819befb99594a1e6a48e"},
};

constexpr auto empty_startup_project = R"({"FileVersion":3,"DisableEnginePluginsByDefault":true})";
// The modular Cascade renderer settings register their CVars during cooker startup in 5.9.
constexpr auto cascade_startup_project =
    R"({"FileVersion":3,"DisableEnginePluginsByDefault":true,"Plugins":[{"Name":"Cascade","Enabled":true}]})";

constexpr SelectedPackageBuild qualified_builds[] = {
    {dh::QualifiedUnrealBuild::ue53, "Epic Launcher Unreal 5.3.2 CL 29314046 / BuildId 27405482", ue53_files,
     empty_startup_project, "-DPCVars=cook.displaymode=4", NullRhiShaderModel::EngineDefault,
     dh::PakListingFormat::LegacyMount},
    {dh::QualifiedUnrealBuild::ue54, "Epic Launcher Unreal 5.4.4 CL 35576357 / BuildId 33043543", ue54_files,
     empty_startup_project, "-DPCVars=cook.displaymode=4", NullRhiShaderModel::EngineDefault,
     dh::PakListingFormat::LegacyMount},
    // Avoid the Nanite teardown crash in the 5.5 NullRHI SM6 boot probe.
    {dh::QualifiedUnrealBuild::ue55, "Epic Launcher Unreal 5.5.4 CL 40574608 / BuildId 37670630", ue55_files,
     empty_startup_project, "-DPCVars=cook.displaymode=4", NullRhiShaderModel::SM5},
    {dh::QualifiedUnrealBuild::ue56, "Epic Launcher Unreal 5.6.1 CL 44394996 / BuildId 43139311", ue56_files,
     empty_startup_project, "-DPCVars=cook.displaymode=4"},
    {dh::QualifiedUnrealBuild::ue57, "Epic Launcher Unreal 5.7.4 CL 51494982 / BuildId 47537391", ue57_files,
     empty_startup_project, "-DPCVars=cook.displaymode=4"},
    {dh::QualifiedUnrealBuild::ue58, "Epic Launcher Unreal 5.8.4 CL 58902052 / BuildId 55116800", ue58_files,
     empty_startup_project},
    {dh::QualifiedUnrealBuild::ue59, "Epic Launcher Unreal 5.9.0 CL 61469031 / BuildId 61469031", ue59_files,
     cascade_startup_project},
};

const std::string source_package_label = dh::unreal_detail::source_package_label();
const SelectedPackageBuild source_package_build{
    dh::QualifiedUnrealBuild::ue59_source, source_package_label, {}, cascade_startup_project};

bool supports_io_store(const SelectedPackageBuild &build)
{
    return build.build == dh::QualifiedUnrealBuild::ue59 ||
           build.build == dh::QualifiedUnrealBuild::ue59_source;
}

const SelectedPackageBuild *selected_package_build(
    const fs::path &root, dh::HostTarget target,
    std::optional<dh::source_control::EngineImport> *import = nullptr)
{
#if defined(_M_X64)
    if (!root.empty() && target == dh::HostTarget::Windows)
    {
        if (!fs::exists(root / "Engine/Build/InstalledBuild.txt"))
        {
            const auto engine = dh::inspect_unreal_engine(root, target);
            if (import)
            {
                *import = engine.perforce_import;
            }

            return dh::matches_unreal_source_recipe(engine) ? &source_package_build : nullptr;
        }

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

constexpr std::string_view content_report_filename = "content-report.json";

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

std::string_view container_name(dh::PackageContainer container)
{
    using dh::PackageContainer;
    switch (container)
    {
    case PackageContainer::Pak:
        return "pak";
    case PackageContainer::IoStore:
        return "iostore";
    case PackageContainer::ProjectDefault:
        return "project_default";
    }

    throw std::logic_error("Unknown package container");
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
           << (inventory.mode ? json_string(container_name(*inventory.mode)) : "null")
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
                     const std::optional<ContentReport> &policy)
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
           << ",\n\"requested_container\":" << json_string(container_name(requested))
           << ",\n\"container\":" << (inventory.mode ? json_string(container_name(*inventory.mode)) : "null")
           << ",\n\"role\":" << json_string(dh::build::role_name(identity.role))
           << ",\n\"configuration\":" << json_string(dh::build::configuration_name(identity.configuration))
           << ",\n\"platform\":" << json_string(dh::build::platform_name(identity.platform))
           << ",\n\"identity\":" << dh::artifacts::identity_json(identity);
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
UnrealBuildIdentity identify_unreal_environment(const fs::path &root)
{
    constexpr std::string_view version_file = "Build/Build.version";
    constexpr std::string_view installed_file = "Build/InstalledBuild.txt";
    constexpr std::string_view modules_file = "Binaries/Win64/UnrealEditor.modules";
    const auto engine = root / "Engine";
    std::string version_digest, installed_digest, modules_digest;
    try
    {
        version_digest = artifacts::measure(engine / version_file).sha256;
        installed_digest = artifacts::measure(engine / installed_file).sha256;
        modules_digest = artifacts::measure(engine / modules_file).sha256;
    }
    catch (const std::runtime_error &error)
    {
        throw std::runtime_error("Cannot identify Unreal engine.default installation: " +
                                 std::string(error.what()));
    }

    const auto matches_identity = [&](std::span<const BuildFingerprint> fingerprints) {
        const auto matches = [&](std::string_view path, const std::string &digest) {
            const auto file = std::ranges::find(fingerprints, path, &BuildFingerprint::path);
            return file != fingerprints.end() && file->sha256 == digest;
        };
        return matches(version_file, version_digest) && matches(installed_file, installed_digest) &&
               matches(modules_file, modules_digest);
    };
    for (const auto &build : qualified_builds)
    {
        if (matches_identity(build.fingerprints))
        {
            return qualified_unreal_identity(build.build);
        }
    }

    throw std::runtime_error("Unreal engine.default has no qualified recipe for the installation at " +
                             utf8(root) +
                             ". Select an exact Epic Launcher build listed in "
                             "docs/unreal-package-qualification.md.");
}

EngineAdapter unreal_package_adapter(const fs::path &root, HostTarget target)
{
    if (const auto *build = selected_package_build(root, target))
    {
        try
        {
            if (build != &source_package_build)
            {
                locate(root, target);
            }

            static constexpr Capability capabilities[]{
                Capability::EditorBuild,      Capability::AssetValidation, Capability::AutomationTests,
                Capability::Compilation,      Capability::Packaging,       Capability::PackageSceneSelection,
                Capability::PackageBootScene, Capability::StrictPackage};
            static constexpr auto ue59_capabilities = [] {
                std::array<Capability, std::size(capabilities) + 2> extended{};
                std::ranges::copy(capabilities, extended.begin());
                extended[std::size(capabilities)] = Capability::PackageIoStore;
                extended.back() = Capability::PackageContentPolicy;
                return extended;
            }();
            return {unreal_provider,
                    supports_io_store(*build) ? std::span<const Capability>(ue59_capabilities) : capabilities,
                    unreal_package_naming};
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
class StrictPackageVerification
{
  public:
    static artifacts::VerifiedProduct product(
        const fs::path &source, const fs::path &stage, build::Identity identity,
        artifacts::FileInventory files, const ResolvedPackageOptions &options, std::string engine_revision,
        PackageContainer container, bool legacy_schema1,
        std::optional<artifacts::ContentQualification> content_policy,
        const std::optional<source_control::EngineImport> &engine_import,
        std::int64_t engine_build_changelist)
    {
        artifacts::StrictGameQualification qualification;
        qualification.container = container;
        qualification.content_policy = std::move(content_policy);
        for (const auto &scene : options.scenes)
        {
            if (std::ranges::find(qualification.scenes, scene.asset_id) == qualification.scenes.end())
            {
                qualification.scenes.push_back(scene.asset_id);
            }
        }

        if (options.boot)
        {
            qualification.boot_scene = options.boot->asset_id;
        }

        const auto perforce = package_snapshot(options);
        if (perforce && perforce->state != source_control::State::Verified)
        {
            throw std::runtime_error("Verified package requires a clean, complete Perforce project snapshot");
        }

        artifacts::Manifest manifest{
            artifacts::GamePackage{identity.role},
            {.project = utf8(source.filename()),
             .build = std::move(identity),
             .engine_revision = std::move(engine_revision),
             .source_provider = perforce                  ? std::optional(artifacts::SourceProvider::Perforce)
                                : options.source_revision ? std::optional(artifacts::SourceProvider::Git)
                                                          : std::nullopt,
             .source_revision = options.source_revision,
             .source_changelist = perforce ? perforce->change : std::nullopt,
             .source_code_changelist = perforce ? perforce->code_change : std::nullopt,
             .engine_import_changelist = engine_import ? std::optional(engine_import->change) : std::nullopt,
             .engine_import_sha256 =
                 engine_import ? std::optional(engine_import->attestation_sha256) : std::nullopt,
             .engine_build_changelist =
                 engine_import ? std::optional(engine_build_changelist) : std::nullopt},
            std::move(files),
            std::move(qualification),
            options.name};
        return {std::move(manifest), stage, legacy_schema1,
                options.content_policy ? stage.parent_path() / content_report_filename : fs::path{}};
    }
};

engine::CompletedOperation package_selected(const fs::path &engine_root, HostTarget target,
                                            const ResolvedBuild &variant,
                                            const ResolvedPackageOptions &options, const fs::path &source,
                                            const fs::path &output,
                                            std::optional<dh::artifacts::VerifiedProduct> *verified,
                                            const UnrealProcessContext &process)
{
    std::optional<dh::source_control::EngineImport> engine_import;
    const auto *build = selected_package_build(engine_root, target, &engine_import);
    const auto requested = options.container.value_or(PackageContainer::Pak);
    if (!build || (requested != PackageContainer::Pak && !supports_io_store(*build)))
    {
        throw std::invalid_argument(
            "Unreal selected packaging requires a qualified engine and container mode");
    }

    if (options.content_policy && !supports_io_store(*build))
    {
        throw std::invalid_argument(
            "Unreal content policy enforcement requires a qualified UE 5.9.0 installation");
    }

    const auto tools = locate(engine_root, target);
    dh::validate_unreal_package_output(source, output);
    create_fresh_directory(output);
    dh::ExpectedPackages expected;
    StageInventory inventory;
    dh::PackageReasons selected;
    std::optional<ContentReport> policy;
    dh::PackageComparison comparison;
    const bool strict = options.strict.value_or(false);
    std::optional<bool> booted = options.boot ? std::optional(false) : std::nullopt;
    std::vector<std::string> errors;
    const auto stage = output / stage_directory;
    fs::path boot_executable;
    auto identity = variant.identity(unreal_provider);
    identity.engine_build = build->label;
    bool inventory_complete = false;
    const auto evaluate_policy = [&] {
        if (options.content_policy)
        {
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
                                    std::to_string(policy->blocked) +
                                    " finding(s). See content-report.json.");
            }
        }
    };
    const auto write_report = [&](std::string_view status) {
        write_inventory(output, *build, identity, boot_executable, expected, inventory, comparison, status,
                        booted, errors, options.name, requested, policy);
    };
    const auto project = output / "project" / source.filename();
    try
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
                       {"BuildTarget", "-target=Editor", "-project=" + utf8(project), "-notools",
                        "-unattended", "-nop4"},
                       process);
        }

        const auto project_list = list_cook(tools, project, output, "source-cook-list", maps, true,
                                            build->cook_instigators, process);
        dh::cook_list_packages(project_list, selected);
        const auto source_graph = read_source_graph(project);
        expected = dh::expected_packages(source_graph, selected, {});
        require_supported_dependencies(source_graph, expected);
        const auto baseline = output / "engine-startup/EngineStartup.uproject";
        create_fresh_directory(baseline.parent_path());
        write_evidence(baseline, build->startup_project);
        const auto startup_list = list_cook(tools, baseline, output, "engine-startup", "/Engine/Maps/Entry",
                                            false, build->cook_instigators, process);
        for (auto &[id, evidence] : dh::cook_list_packages(
                 startup_list, {{"/engine/maps/entry", "Installed BaseEngine.ini ServerDefaultMap"}}))
        {
            if (id.starts_with("/engine/"))
            {
                evidence.required = false;
                expected.try_emplace(id, std::move(evidence));
            }
        }

        auto args = package_variant_arguments(variant, target, project, stage);
        args.insert(args.end(),
                    {"-unrealexe=" + utf8(tools.editor), "-map=" + maps, "-SkipCookingEditorContent"});
        if (requested != PackageContainer::ProjectDefault)
        {
            args.emplace_back(requested == PackageContainer::IoStore ? "-iostore" : "-skipiostore");
        }

        invoke_uat(tools, output, "uat", std::move(args), process);
    }
    catch (const std::exception &e)
    {
        errors.emplace_back(e.what());
        evaluate_policy();
        write_report("failed");
        return {1, {}, e.what()};
    }

    const auto project_name = utf8(source.stem());
    try
    {
        inspect_stage(tools, output, stage, project_name, *build, requested, inventory, process);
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

    if (errors.empty())
    {
        const bool require_target_evidence = supports_io_store(*build) || variant.specification.target ||
                                             (strict && verified && identity.target);
        try
        {
            const auto observed = staged_target(engine_root, project, identity, inventory,
                                                variant.specification.target.has_value(), *build);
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
            if (build->boot_shader_model == NullRhiShaderModel::SM5)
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

    evaluate_policy();
    const bool strict_verified = policy ? comparison.verified(policy->explained) : comparison.verified();
    const bool ok = errors.empty() && comparison.missing.empty() && (!strict || strict_verified);
    write_report(ok ? (strict ? "verified" : "selection-checked") : "failed");
    if (ok && strict && verified)
    {
        if (const auto snapshot = package_snapshot(options);
            snapshot && inspect_unreal_project_source(source).perforce != snapshot)
        {
            throw std::runtime_error("Perforce project source changed during package verification");
        }

        const bool legacy_schema1 = *inventory.mode == PackageContainer::Pak &&
                                    build != &source_package_build && !variant.specification.target &&
                                    identity.configuration == build::BuildConfiguration::Development;
        const auto qualified_engine = qualified_unreal_identity(build->build);
        verified->emplace(StrictPackageVerification::product(
            source, stage, std::move(identity), std::move(inventory.files), options,
            qualified_engine.source_revision.hex.empty() ? std::to_string(qualified_engine.changelist)
                                                         : std::string(qualified_engine.source_revision.hex),
            *inventory.mode, legacy_schema1 && !policy && !options.source_proof && !engine_import,
            policy ? std::optional(std::move(policy->qualification)) : std::nullopt, engine_import,
            qualified_engine.changelist));
    }

    return {0, engine::package_evidence(ok, stage, strict)};
}
} // namespace dh::unreal_detail
#endif
