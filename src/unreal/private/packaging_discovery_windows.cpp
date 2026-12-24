#include "adapter_internals.hpp"
#include "packaging_discovery.hpp"
#include <algorithm>
#include <array>
#include <platform_contracts/paths.hpp>
#include <unreal/adapter.hpp>

namespace fs = std::filesystem;

namespace dh::unreal_discovery
{
namespace
{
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

} // namespace

const std::string source_package_label = dh::unreal_detail::source_package_label();
const SelectedPackageBuild source_package_build{
    dh::QualifiedUnrealBuild::ue59_source, source_package_label, {}, cascade_startup_project};

bool supports_io_store(const SelectedPackageBuild &build)
{
    return build.build == dh::QualifiedUnrealBuild::ue59 ||
           build.build == dh::QualifiedUnrealBuild::ue59_source;
}

Result<const SelectedPackageBuild *> selected_package_build(
    const fs::path &root, dh::HostTarget target, std::optional<dh::source_control::EngineImport> *import,
    dh::source_control::InspectEngine inspect_source)
{
    if (!root.empty() && supports_unreal_source_setup(target))
    {
        std::error_code status;
        const bool installed = fs::exists(root / "Engine/Build/InstalledBuild.txt", status);
        if (status)
        {
            return Result<const SelectedPackageBuild *>::failure(
                {ErrorCode::IoFailure, "Cannot inspect Unreal InstalledBuild.txt: " + status.message()});
        }

        if (!installed)
        {
            const auto engine = dh::inspect_unreal_engine(root, target, inspect_source);
            if (import)
            {
                *import = engine.perforce_import;
            }

            return Result<const SelectedPackageBuild *>::success(
                dh::matches_unreal_source_recipe(engine) ? &source_package_build : nullptr);
        }

        for (const auto &build : qualified_builds)
        {
            if (std::ranges::all_of(build.fingerprints, [&](const auto &file) {
                    auto measured = dh::artifacts::measure(root / "Engine" / file.path);
                    return measured && measured.value_if()->sha256 == file.sha256;
                }))
            {
                return Result<const SelectedPackageBuild *>::success(&build);
            }
        }
    }

    return Result<const SelectedPackageBuild *>::success(nullptr);
}

} // namespace dh::unreal_discovery

namespace dh
{
Result<UnrealBuildIdentity> identify_unreal_environment(const fs::path &root)
{
    using namespace unreal_discovery;
    constexpr std::string_view version_file = "Build/Build.version";
    constexpr std::string_view installed_file = "Build/InstalledBuild.txt";
    constexpr std::string_view modules_file = "Binaries/Win64/UnrealEditor.modules";
    const auto engine = root / "Engine";
    const auto fingerprint = [&](std::string_view file) {
        auto evidence = artifacts::measure(engine / file);
        if (auto *error = evidence.error_if())
        {
            error->message = "Cannot identify Unreal engine.default installation: " + error->message;
        }

        return evidence;
    };
    auto version = fingerprint(version_file);
    if (auto *error = version.error_if())
    {
        return Result<UnrealBuildIdentity>::failure(std::move(*error));
    }

    auto installed = fingerprint(installed_file);
    if (auto *error = installed.error_if())
    {
        return Result<UnrealBuildIdentity>::failure(std::move(*error));
    }

    auto modules = fingerprint(modules_file);
    if (auto *error = modules.error_if())
    {
        return Result<UnrealBuildIdentity>::failure(std::move(*error));
    }

    const auto matches_identity = [&](std::span<const BuildFingerprint> fingerprints) {
        const auto matches = [&](std::string_view path, const std::string &digest) {
            const auto file = std::ranges::find(fingerprints, path, &BuildFingerprint::path);
            return file != fingerprints.end() && file->sha256 == digest;
        };
        return matches(version_file, version.value_if()->sha256) &&
               matches(installed_file, installed.value_if()->sha256) &&
               matches(modules_file, modules.value_if()->sha256);
    };
    for (const auto &build : qualified_builds)
    {
        if (matches_identity(build.fingerprints))
        {
            return qualified_unreal_identity(build.build);
        }
    }

    auto name = platform::path_to_utf8(root);
    if (auto *error = name.error_if())
    {
        return Result<UnrealBuildIdentity>::failure(std::move(*error));
    }

    return Result<UnrealBuildIdentity>::failure(
        {ErrorCode::Unavailable,
         "Unreal engine.default has no qualified recipe for the installation at " + *name.value_if() +
             ". Select an exact Epic Launcher build listed in docs/unreal-package-qualification.md."});
}

EngineAdapter unreal_package_adapter(const fs::path &root, HostTarget target,
                                     source_control::InspectEngine inspect_source)
{
    using namespace unreal_discovery;
    auto selected = selected_package_build(root, target, nullptr, inspect_source);
    if (selected && *selected.value_if())
    {
        const auto *build = *selected.value_if();
        if (build != &source_package_build && !locate(root, target))
        {
            // Missing or unreadable tools leave the base capabilities available.
            return unreal_adapter;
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

    return unreal_adapter;
}

} // namespace dh
