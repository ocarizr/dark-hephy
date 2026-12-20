#include "darkhephy/unreal/perforce_source.hpp"
#include "darkhephy/unreal/unreal_environment.hpp"
#include "darkhephy/unreal/unreal_targets.hpp"
#include <CppUnitTest.h>
#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <map>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
namespace
{
namespace fs = std::filesystem;
using namespace dh::build;
using dh::UnrealTargetEligibility;

constexpr auto windows = dh::HostTarget::Windows;
constexpr auto engine = "EngineRoot";
constexpr auto project = "Project/Harbor.uproject";
constexpr auto base_ini = "EngineRoot/Engine/Config/BaseEngine.ini";
constexpr auto installed_marker = "EngineRoot/Engine/Build/InstalledBuild.txt";
constexpr auto ubt = "EngineRoot/Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll";

struct TargetFixture
{
    fs::path root =
        fs::temp_directory_path() /
        ("dh-unreal-targets-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    TargetFixture()
    {
        write("EngineRoot/Engine/Build/Build.version", R"({"MajorVersion":5,"Changelist":123})");
        write(project, R"({"FileVersion":3,"Modules":[{"Name":"Harbor","Type":"Runtime"}]})");
        write(ubt, "ubt");
        write("EngineRoot/Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll", "uat");
        write("EngineRoot/Engine/Binaries/ThirdParty/DotNet/8.0.300/win-x64/dotnet.exe", "dotnet");
        write("EngineRoot/Engine/Binaries/Win64/UnrealEditor-Cmd.exe", "editor");
    }

    ~TargetFixture()
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }

    void write(std::string_view path, std::string_view content) const
    {
        const auto file = root / path;
        fs::create_directories(file.parent_path());
        std::ofstream(file, std::ios::binary) << content;
    }

    void target(std::string_view name, std::string_view type, std::string_view attributes = {},
                std::string_view extra = {}) const
    {
        const std::string n(name);
        write("Project/Source/" + n + ".Target.cs",
              "using UnrealBuildTool;\n" + std::string(attributes) + "\npublic class " + n +
                  "Target : TargetRules { public " + n +
                  "Target(TargetInfo Target) : base(Target) { /* Type = TargetType.Server; */ Type = "
                  "TargetType." +
                  std::string(type) + "; ExtraModuleNames.Add(\"Harbor\"); " + std::string(extra) + " } }");
    }

    void installed(std::string_view rows) const
    {
        write(installed_marker, "");
        write(base_ini, "[InstalledPlatforms]\nHasInstalledPlatformInfo=true\n" + std::string(rows));
    }

    void source_built() const
    {
        write("EngineRoot/Engine/Source/Programs/UnrealBuildTool/UnrealBuildTool.csproj", "<Project/>");
        write("EngineRoot/Engine/Source/Programs/UnrealBuildTool/Platform/Windows/UEBuildWindows.cs",
              "platform registration");
    }

    dh::UnrealTargetDiscovery discover() const
    {
        return dh::discover_unreal_targets(root / engine, root / project, windows);
    }

    auto snapshot() const
    {
        std::map<fs::path, std::string> files;
        for (const auto &entry : fs::recursive_directory_iterator(root))
        {
            std::string content;
            if (entry.is_regular_file())
            {
                std::ifstream input(entry.path(), std::ios::binary);
                content.assign(std::istreambuf_iterator<char>(input), {});
            }

            files.emplace(entry.path().lexically_relative(root), content);
        }

        return files;
    }
};

BuildSpecification request(BuildRole role, BuildConfiguration config,
                           BuildOperation operation = BuildOperation::Build)
{
    return {operation, role, config, TargetPlatform::Windows};
}

constexpr auto game_development =
    "+InstalledPlatformConfigurations=(PlatformName=\"Win64\",Configuration=\"Development\","
    "PlatformType=\"Game\",Architecture=\"x64\",ProjectType=\"Any\")\n";
} // namespace

TEST_CLASS(UnrealTargetTests)
{
  public:
    TEST_METHOD(PerforceIdentityUsesTheSyncedRevisionAndTheLastCodeChange)
    {
        using namespace dh::source_control;
        const Revisions have{{"//Harbor/Main/Game/Game.uproject", {1, 3}},
                             {"//Harbor/Main/Game/Content/Map.umap", {1, 8}}};
        const Revisions expected = have;
        const auto source = qualify_snapshot(have, expected, 8, 3, false);
        Assert::IsTrue(source.state == State::Verified);
        Assert::IsTrue(source.change == 8 && source.code_change == 3);
        Assert::IsTrue(source.revision() == "8");
    }

    TEST_METHOD(PerforceIdentityRefusesPartialMixedAndLocallyModifiedSnapshots)
    {
        using namespace dh::source_control;
        const Revisions expected{{"//Harbor/Main/Game/Game.uproject", {2, 8}},
                                 {"//Harbor/Main/Game/Content/Map.umap", {1, 7}}};
        auto have = expected;
        have.erase("//Harbor/Main/Game/Content/Map.umap");
        Assert::IsTrue(qualify_snapshot(have, expected, 8, 8, false).state == State::Inconsistent);
        have = expected;
        have.at("//Harbor/Main/Game/Game.uproject") = {1, 3};
        Assert::IsFalse(qualify_snapshot(have, expected, 8, 8, false).revision().has_value());
        Assert::IsTrue(qualify_snapshot(expected, expected, 8, 8, true).state == State::Modified);
    }

    TEST_METHOD(SourceNetFxRequirementFollowsEditorAndPackagingCapabilities)
    {
        using namespace dh::environment;
        constexpr dh::source_control::GitRevisionView revision{"3eff67728f3af055923319b71972e86b39cc77bd"};
        constexpr dh::UnrealBuildIdentity source{
            dh::UnrealDistribution::Source, {5, 9, 0}, 0, "", {}, revision};
        const RequirementId netfx{RequirementKind::sdk, "netfx_sdk"};
        const auto resolve = [&](dh::Capability capability) {
            const std::array capabilities{capability};
            using enum dh::UnrealEnvironmentPlatform;
            return dh::resolve_unreal_environment(source, Win64, Win64, capabilities);
        };
        for (const auto capability : {dh::Capability::EditorBuild, dh::Capability::Packaging})
        {
            const auto recipe = resolve(capability);
            const auto &requirements = std::get<ResolvedEnvironment>(recipe.requirements);
            Assert::IsTrue(requirements.at(netfx).versions.minimum() == Version{4, 6});
            Assert::IsFalse(requirements.at(netfx).versions.maximum().has_value());
            Assert::IsTrue(dh::unreal_source_machine_component(netfx).has_value());
        }

        for (const auto capability : {dh::Capability::Compilation, dh::Capability::AssetValidation})
        {
            Assert::IsFalse(std::get<ResolvedEnvironment>(resolve(capability).requirements).contains(netfx));
        }
    }

    TEST_METHOD(InspectsCheckoutAndIndependentSourceToolReadiness)
    {
        TargetFixture fixture;
        fixture.source_built();
        fixture.target("Marina", "Game");
        fixture.target("Workshop", "Editor");
        fixture.write("EngineRoot/Engine/Build/Build.version", R"({"MajorVersion":5,"Changelist":0})");
        constexpr auto editor = "EngineRoot/Engine/Binaries/Win64/UnrealEditor-Cmd.exe";
        constexpr auto dotnet = "EngineRoot/Engine/Binaries/ThirdParty/DotNet/8.0.300/win-x64/dotnet.exe";
        constexpr auto automation = "EngineRoot/Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll";
        for (const auto *path : {ubt, editor, dotnet, automation})
        {
            fs::remove(fixture.root / path);
        }

        const auto game = request(BuildRole::Game, BuildConfiguration::Development);
        const auto package =
            request(BuildRole::Game, BuildConfiguration::Development, BuildOperation::Package);
        auto discovery = fixture.discover();
        Assert::IsTrue(discovery.distribution == dh::UnrealBuildDistribution::SourceBuilt);
        Assert::IsTrue(discovery.engine.state == dh::UnrealEngineState::Checkout);
        Assert::IsTrue(discovery.engine.changelist == 0u);
        Assert::IsTrue(!discovery.engine.source_revision);
        Assert::IsTrue(discovery.qualify(game).eligibility == UnrealTargetEligibility::Unknown);

        fixture.write("EngineRoot/UE5.sln", "");
        fixture.write(ubt, "ubt");
        discovery = fixture.discover();
        Assert::IsTrue(discovery.engine.state == dh::UnrealEngineState::PartiallyPrepared);
        Assert::IsTrue(discovery.engine.compile_blocker.find(".NET") != std::string::npos);

        fixture.write(dotnet, "dotnet");
        discovery = fixture.discover();
        Assert::IsTrue(discovery.qualify(game).eligibility == UnrealTargetEligibility::Eligible);
        Assert::IsTrue(discovery.engine.state == dh::UnrealEngineState::PartiallyPrepared);
        Assert::IsTrue(discovery.qualify(package).eligibility == UnrealTargetEligibility::Unknown);

        fixture.write(editor, "editor");
        discovery = fixture.discover();
        Assert::IsTrue(discovery.engine.state == dh::UnrealEngineState::EditorAvailable);
        Assert::IsTrue(discovery.engine.launch_blocker.empty());
        Assert::IsTrue(discovery.engine.package_blocker.find("AutomationTool.dll") != std::string::npos);

        fixture.write(automation, "uat");
        const auto before = fixture.snapshot();
        discovery = fixture.discover();
        Assert::IsTrue(discovery.engine.package_blocker.empty());
        Assert::IsTrue(discovery.qualify(package).eligibility == UnrealTargetEligibility::Eligible);
        Assert::IsTrue(fixture.snapshot() == before);

        fixture.write("EngineRoot/Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe", "dotnet");
        discovery = fixture.discover();
        Assert::IsTrue(discovery.engine.dotnet_hosts.size() == 2);
        Assert::IsTrue(discovery.engine.compile_blocker.find("ambiguous") != std::string::npos);
        Assert::IsTrue(discovery.qualify(package).eligibility == UnrealTargetEligibility::Unknown);
    }

    TEST_METHOD(RejectsUnsupportedAndAmbiguousEngineMetadataBeforeClassifyingSource)
    {
        TargetFixture fixture;
        fixture.source_built();
        constexpr auto version = "EngineRoot/Engine/Build/Build.version";
        for (const auto *text :
             {R"({"MajorVersion":4,"Changelist":0})", R"({"MajorVersion":5,"Changelist":0,"Changelist":123})",
              R"({"MajorVersion":5,"Changelist":99999999999999999999})"})
        {
            fixture.write(version, text);
            const auto inspected = fixture.discover().engine;
            Assert::IsTrue(inspected.distribution == dh::UnrealBuildDistribution::Unknown);
            Assert::IsTrue(!inspected.metadata_blocker.empty());
        }

        fixture.write(version, R"({"MajorVersion":5,"Changelist":0})");
        fs::create_directories(fixture.root / installed_marker);
        const auto inspected = fixture.discover().engine;
        Assert::IsTrue(inspected.state == dh::UnrealEngineState::Unknown);
        Assert::IsTrue(inspected.metadata_blocker.find("InstalledBuild.txt") != std::string::npos);
    }
    TEST_METHOD(UsesDeclaredRolesAndCustomNamesWithSourceBuiltEngine)
    {
        TargetFixture fixture;
        fixture.source_built();
        fixture.target("HarborClient", "Editor");
        fixture.target("Marina", "Game");
        fixture.target("Breakwater", "Client");
        fixture.target("Lighthouse", "Server",
                       "[SupportedConfigurations(UnrealTargetConfiguration.Development, "
                       "UnrealTargetConfiguration.Shipping)]");
        const auto before = fixture.snapshot();
        const auto discovered = fixture.discover();
        Assert::IsTrue(discovered.distribution == dh::UnrealBuildDistribution::SourceBuilt);
        Assert::IsTrue(discovered.project_kind == dh::UnrealProjectKind::Native);
        Assert::AreEqual(size_t{4}, discovered.targets.size());
        const auto server = discovered.qualify(
            request(BuildRole::Server, BuildConfiguration::Shipping, BuildOperation::Package));
        Assert::IsTrue(server.eligibility == UnrealTargetEligibility::Eligible);
        Assert::IsTrue(server.target.has_value());
        Assert::AreEqual("Lighthouse", server.target->name.c_str());
        const auto editor = discovered.qualify(request(BuildRole::Editor, BuildConfiguration::Debug));
        Assert::IsTrue(editor.eligibility == UnrealTargetEligibility::Eligible);
        Assert::IsTrue(editor.target.has_value());
        Assert::AreEqual("HarborClient", editor.target->name.c_str());
        const auto client = discovered.qualify(request(BuildRole::Client, BuildConfiguration::Test));
        Assert::IsTrue(client.eligibility == UnrealTargetEligibility::Eligible);
        Assert::IsTrue(client.target.has_value());
        Assert::AreEqual("Breakwater", client.target->name.c_str());
        const auto restricted = discovered.qualify(request(BuildRole::Server, BuildConfiguration::DebugGame));
        Assert::IsTrue(restricted.eligibility == UnrealTargetEligibility::Unsupported);
        Assert::IsTrue(restricted.diagnostic.find("server debuggame") != std::string::npos);
        Assert::IsTrue(restricted.diagnostic.find("Lighthouse") != std::string::npos);
        Assert::IsTrue(restricted.diagnostic.find("server shipping") != std::string::npos);
        Assert::IsTrue(fixture.snapshot() == before);
    }

    TEST_METHOD(InstalledMatrixRestrictsRequestsEvenWithProjectRules)
    {
        TargetFixture fixture;
        fixture.installed(game_development);
        fixture.target("Marina", "Game");
        fixture.target("Lighthouse", "Server");
        const auto discovered = fixture.discover();
        Assert::IsTrue(discovered.distribution == dh::UnrealBuildDistribution::Installed);
        const auto available = discovered.qualify(request(BuildRole::Game, BuildConfiguration::Development));
        Assert::IsTrue(available.eligibility == UnrealTargetEligibility::Eligible);
        const auto restricted =
            discovered.qualify(request(BuildRole::Server, BuildConfiguration::Development));
        Assert::IsTrue(restricted.eligibility == UnrealTargetEligibility::Unsupported);
        Assert::IsTrue(restricted.diagnostic.find("installed") != std::string::npos);
        const auto unsupported = discovered.qualify(request(BuildRole::Game, BuildConfiguration::Test));
        Assert::IsTrue(unsupported.eligibility == UnrealTargetEligibility::Unsupported);
        Assert::IsTrue(!unsupported.target.has_value());
    }

    TEST_METHOD(ContentOnlyUsesVerifiedStockReceipt)
    {
        TargetFixture fixture;
        fixture.write(project, R"({"FileVersion":3,"Modules":[]})");
        fixture.installed(game_development);
        constexpr auto receipt = "EngineRoot/Engine/Binaries/Win64/UnrealGame.target";
        fixture.write(receipt, R"({"TargetName":"UnrealGame","TargetType":"Game","Platform":"Win64",
"Architecture":"x64","Version":{"Changelist":123},"Configuration":"Shipping","Launch":"$(EngineDir)/Binaries/Win64/UnrealGame.exe"})");
        fixture.write("EngineRoot/Engine/Binaries/Win64/UnrealGame.exe", "game");
        const auto build_request = request(BuildRole::Game, BuildConfiguration::Development);
        auto discovered = fixture.discover();
        Assert::IsTrue(discovered.project_kind == dh::UnrealProjectKind::ContentOnly);
        Assert::IsTrue(discovered.qualify(build_request).eligibility == UnrealTargetEligibility::Unknown);

        fixture.write(receipt, R"({"TargetName":"UnrealGame","TargetType":"Game","Platform":"Win64",
"Architecture":"x64","Version":{"Changelist":123},"Configuration":"Development","Launch":"$(EngineDir)/Binaries/Win64/UnrealGame.exe"})");
        const auto before = fixture.snapshot();
        discovered = fixture.discover();
        Assert::AreEqual(size_t{1}, discovered.targets.size());
        const auto qualified = discovered.qualify(build_request);
        Assert::IsTrue(qualified.eligibility == UnrealTargetEligibility::Eligible);
        Assert::IsTrue(qualified.target.has_value());
        Assert::AreEqual("UnrealGame", qualified.target->name.c_str());
        Assert::IsTrue(fixture.snapshot() == before);

        fs::remove(fixture.root / ubt);
        const auto missing_tool = fixture.discover().qualify(build_request);
        Assert::IsTrue(missing_tool.eligibility == UnrealTargetEligibility::Unknown);
        Assert::IsTrue(missing_tool.diagnostic.find("UnrealBuildTool.dll") != std::string::npos);
        fixture.write(ubt, "ubt");

        fixture.write(receipt, R"({"TargetName":"UnrealGame","TargetType":"Game","Platform":"Win64",
"Architecture":"x64","Version":{"Changelist":456},"Configuration":"Development",
"Launch":"$(EngineDir)/Binaries/Win64/UnrealGame.exe"})");
        Assert::IsTrue(fixture.discover().qualify(build_request).eligibility ==
                       UnrealTargetEligibility::Unknown);
        fixture.write(project, R"({"FileVersion":3,"Plugins":[{"Name":"NativePlugin","Enabled":true}]})");
        const auto hybrid = fixture.discover().qualify(build_request);
        Assert::IsTrue(hybrid.eligibility == UnrealTargetEligibility::Unknown);
        Assert::IsTrue(hybrid.diagnostic.find("temporary native target") != std::string::npos);
    }

    TEST_METHOD(DistinguishesMissingAmbiguousAndUninterpretedTargetRules)
    {
        TargetFixture fixture;
        fixture.source_built();
        fixture.target("Marina", "Game");
        const auto server = request(BuildRole::Server, BuildConfiguration::Development);
        const auto game = request(BuildRole::Game, BuildConfiguration::Development);
        Assert::IsTrue(fixture.discover().qualify(server).eligibility ==
                       UnrealTargetEligibility::Unsupported);
        fixture.target("AnotherGame", "Game");
        const auto ambiguous = fixture.discover().qualify(game);
        Assert::IsTrue(ambiguous.eligibility == UnrealTargetEligibility::Ambiguous);
        Assert::IsTrue(ambiguous.diagnostic.find("AnotherGame") != std::string::npos);
        Assert::IsTrue(ambiguous.diagnostic.find("Marina") != std::string::npos);
        auto named = game;
        named.target = "Marina";
        const auto selected = fixture.discover().qualify(named);
        Assert::IsTrue(selected.eligibility == UnrealTargetEligibility::Eligible);
        Assert::IsTrue(selected.target && selected.target->name == *named.target);
        named.target = "marina";
        Assert::IsTrue(fixture.discover().qualify(named).eligibility == UnrealTargetEligibility::Unsupported);
        named.target = "Marina";
        fixture.write("Project/Source/Alternate/marina.Target.cs", R"(using UnrealBuildTool;
public class marinaTarget : TargetRules
{
    public marinaTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Client;
    }
})");
        Assert::IsTrue(fixture.discover().qualify(named).eligibility == UnrealTargetEligibility::Ambiguous);

        fixture.write("Project/Source/HarborServer.Target.cs", R"(using UnrealBuildTool;
public class HarborServerTarget : TargetRules
{
    public HarborServerTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Server;
        if (UseClient(Target)) { Type = TargetType.Client; }
    }
})");
        const auto unknown = fixture.discover().qualify(server);
        Assert::IsTrue(unknown.eligibility == UnrealTargetEligibility::Unknown);
        Assert::IsTrue(unknown.diagnostic.find("HarborServer.Target.cs") != std::string::npos);
    }

    TEST_METHOD(ReusesPortableRulesAndRequiresInstallationEvidence)
    {
        TargetFixture fixture;
        fixture.target("Marina", "Game");
        const auto discovered = fixture.discover();
        Assert::IsTrue(discovered.distribution == dh::UnrealBuildDistribution::Unknown);
        Assert::IsTrue(
            discovered.qualify(request(BuildRole::Game, BuildConfiguration::Development)).eligibility ==
            UnrealTargetEligibility::Unknown);
        const auto package_editor = discovered.qualify(
            request(BuildRole::Editor, BuildConfiguration::Development, BuildOperation::Package));
        Assert::IsTrue(package_editor.eligibility == UnrealTargetEligibility::Unsupported);
        Assert::IsTrue(package_editor.diagnostic.find("cannot be packaged") != std::string::npos);
        auto cross = request(BuildRole::Game, BuildConfiguration::Development);
        cross.platform = TargetPlatform::Linux;
        Assert::IsTrue(discovered.qualify(cross).diagnostic.find("requires a native host") !=
                       std::string::npos);
    }

    TEST_METHOD(ChecksNativeArchitectureProjectTypeAndRequiredInstalledFile)
    {
        TargetFixture fixture;
        fixture.target("Marina", "Game");
        fixture.target("Relay", "Client");
        fixture.installed(
            "+InstalledPlatformConfigurations=(PlatformName=\"Win64\",Configuration=\"Development\","
            "PlatformType=\"Client\",Architecture=\"arm64\")\n"
            "+InstalledPlatformConfigurations=(PlatformName=\"Win64\",Configuration=\"Development\","
            "PlatformType=\"Game\",Architecture=\"x64\",ProjectType=\"Content\")\n"
            "+InstalledPlatformConfigurations=(PlatformName=\"Win64\",Configuration=\"Development\","
            "PlatformType=\"Client\",Architecture=\"x64\",ProjectType=\"Code\","
            "RequiredFile=\"Engine\\Binaries\\Win64\\Client.target\")\n");
        auto client = request(BuildRole::Client, BuildConfiguration::Development);
        client.target = "Relay";
        auto game = request(BuildRole::Game, BuildConfiguration::Development);
        game.target = "Marina";
        auto discovered = fixture.discover();
        const auto missing = discovered.qualify(client);
        Assert::IsTrue(missing.eligibility == UnrealTargetEligibility::Unsupported);
        Assert::IsTrue(missing.diagnostic.find("Client.target") != std::string::npos);
        Assert::IsTrue(discovered.qualify(game).eligibility == UnrealTargetEligibility::Unsupported);
        fixture.write("EngineRoot/Engine/Binaries/Win64/Client.target", "required installed file");
        discovered = fixture.discover();
        Assert::IsTrue(discovered.qualify(client).eligibility == UnrealTargetEligibility::Eligible);
        fixture.target("Relay", "Client", {}, "BuildEnvironment = TargetBuildEnvironment.Unique;");
        const auto unique = fixture.discover().qualify(client);
        Assert::IsTrue(unique.eligibility == UnrealTargetEligibility::Unsupported);
        Assert::IsTrue(unique.diagnostic.find("unique build environment") != std::string::npos);
    }

    TEST_METHOD(PackageRequiresDevelopmentEditorAndPreservesBuildEligibility)
    {
        TargetFixture fixture;
        fixture.source_built();
        fixture.target("Marina", "Game");
        fixture.target("Workshop", "Editor", "[SupportedPlatforms(UnrealTargetPlatform.Linux)]");
        const auto build = request(BuildRole::Game, BuildConfiguration::Development);
        auto package = request(BuildRole::Game, BuildConfiguration::Development, BuildOperation::Package);
        package.target = "Marina";
        auto discovered = fixture.discover();
        Assert::IsTrue(discovered.qualify(build).eligibility == UnrealTargetEligibility::Eligible);
        const auto cannot_package = discovered.qualify(package);
        Assert::IsTrue(cannot_package.eligibility == UnrealTargetEligibility::Unsupported);
        Assert::IsTrue(cannot_package.diagnostic.find("Workshop excludes") != std::string::npos);
        fixture.target("Workshop", "Editor", "[SupportedPlatforms(UnrealTargetPlatform.Win64)]");
        discovered = fixture.discover();
        Assert::IsTrue(discovered.qualify(package).eligibility == UnrealTargetEligibility::Eligible);
        fs::remove(fixture.root / "EngineRoot/Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll");
        Assert::IsTrue(fixture.discover().qualify(package).eligibility == UnrealTargetEligibility::Unknown);
    }

    TEST_METHOD(SourceClientAndServerPackagesRequireAutomationTool)
    {
        TargetFixture fixture;
        fixture.source_built();
        fixture.target("Breakwater", "Client");
        fixture.target("Lighthouse", "Server");
        fixture.target("Workshop", "Editor");
        const auto prepared = fixture.discover();
        fs::remove(fixture.root / "EngineRoot/Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll");
        const auto incomplete = fixture.discover();

        for (const auto role : {BuildRole::Client, BuildRole::Server})
        {
            auto package = request(role, BuildConfiguration::Development, BuildOperation::Package);
            package.target = role == BuildRole::Client ? "Breakwater" : "Lighthouse";
            Assert::IsTrue(prepared.qualify(package).eligibility == UnrealTargetEligibility::Eligible);
            const auto result = incomplete.qualify(package);
            Assert::IsTrue(result.eligibility == UnrealTargetEligibility::Unknown);
            Assert::IsTrue(result.diagnostic.find("AutomationTool.dll") != std::string::npos);
            package.operation = BuildOperation::Build;
            Assert::IsTrue(incomplete.qualify(package).eligibility == UnrealTargetEligibility::Eligible);
        }
    }

    TEST_METHOD(MissingOrOverriddenMatrixAndMalformedProjectStayUnknown)
    {
        TargetFixture fixture;
        fixture.target("Marina", "Game");
        fixture.write(installed_marker, "");
        const auto game = request(BuildRole::Game, BuildConfiguration::Development);
        auto discovered = fixture.discover();
        Assert::IsTrue(discovered.distribution == dh::UnrealBuildDistribution::Installed);
        Assert::IsTrue(discovered.qualify(game).eligibility == UnrealTargetEligibility::Unknown);
        fixture.installed(game_development);
        fixture.write("EngineRoot/Engine/Config/Windows/WindowsEngine.ini",
                      "[InstalledPlatforms]\n!InstalledPlatformConfigurations=ClearArray\n");
        Assert::IsTrue(fixture.discover().qualify(game).eligibility == UnrealTargetEligibility::Unknown);
        fs::remove(fixture.root / "EngineRoot/Engine/Config/Windows/WindowsEngine.ini");
        fixture.write(project, R"({"FileVersion":3,"Modules":[],"Modules":[]})");
        discovered = fixture.discover();
        Assert::IsTrue(discovered.project_kind == dh::UnrealProjectKind::Unknown);
        Assert::IsTrue(discovered.qualify(game).eligibility == UnrealTargetEligibility::Unknown);
    }

    TEST_METHOD(ReadsExactLauncherInstallationsWhenRequested)
    {
        const auto root = _wgetenv(L"DARKHEPHY_QUALIFY_TARGETS_ROOT");
        if (!root || !*root)
        {
            Assert::IsNull(_wgetenv(L"DARKHEPHY_QUALIFY_TARGETS"),
                           L"Blocked: Set DARKHEPHY_QUALIFY_TARGETS_ROOT for the seven Launcher installs.");
            Assert::Fail(L"[DarkHephy qualification skipped] Set DARKHEPHY_QUALIFY_TARGETS_ROOT for the "
                         L"seven Launcher installs.");
        }

        using Build = dh::QualifiedUnrealBuild;
        constexpr std::array installs{
            std::pair{"UE_5.3", Build::ue53}, std::pair{"UE_5.4", Build::ue54},
            std::pair{"UE_5.5", Build::ue55}, std::pair{"UE_5.6", Build::ue56},
            std::pair{"UE_5.7", Build::ue57}, std::pair{"UE_5.8", Build::ue58},
            std::pair{"UE_5.9", Build::ue59},
        };
        constexpr std::array matrix_roles{BuildRole::Game, BuildRole::Editor, BuildRole::Client,
                                          BuildRole::Server};
        constexpr std::array matrix_configs{BuildConfiguration::Debug, BuildConfiguration::DebugGame,
                                            BuildConfiguration::Development, BuildConfiguration::Test,
                                            BuildConfiguration::Shipping};

        TargetFixture native;
        native.target("Marina", "Game");
        native.target("Workshop", "Editor");
        native.target("Breakwater", "Client");
        native.target("Lighthouse", "Server");
        native.write("Project/Source/Harbor/Harbor.Build.cs", R"(using UnrealBuildTool;
public class Harbor : ModuleRules
{
    public Harbor(ReadOnlyTargetRules Target) : base(Target)
    {
        PublicDependencyModuleNames.Add("Core");
    }
})");
        TargetFixture content;
        content.write(project, R"({"FileVersion":3,"Category":"","Description":""})");
        const auto native_before = native.snapshot();
        const auto content_before = content.snapshot();

        for (const auto &[folder, build] : installs)
        {
            const auto install = fs::path(root) / folder / folder;
            Assert::IsTrue(fs::is_regular_file(install / "Engine/Build/Build.version"),
                           (L"Blocked: missing Launcher installation at " + install.wstring()).c_str());
            const auto qualified = dh::qualified_unreal_identity(build);
            Assert::IsTrue(dh::identify_unreal_environment(install) == qualified, install.c_str());
            const auto native_targets = dh::discover_unreal_targets(install, native.root / project, windows);
            const auto content_targets =
                dh::discover_unreal_targets(install, content.root / project, windows);
            Assert::IsTrue(native_targets.distribution == dh::UnrealBuildDistribution::Installed,
                           install.c_str());
            Assert::IsTrue(content_targets.distribution == dh::UnrealBuildDistribution::Installed,
                           install.c_str());
            for (const auto role : matrix_roles)
            {
                for (const auto config : matrix_configs)
                {
                    for (const auto operation : {BuildOperation::Build, BuildOperation::Package})
                    {
                        const bool game =
                            role == BuildRole::Game && (config == BuildConfiguration::DebugGame ||
                                                        config == BuildConfiguration::Development ||
                                                        config == BuildConfiguration::Shipping);
                        const bool editor = role == BuildRole::Editor && operation == BuildOperation::Build &&
                                            (config == BuildConfiguration::DebugGame ||
                                             config == BuildConfiguration::Development);
                        const auto expected = (game || editor) ? UnrealTargetEligibility::Eligible
                                                               : UnrealTargetEligibility::Unsupported;
                        const auto spec = request(role, config, operation);
                        for (const auto *discovery : {&native_targets, &content_targets})
                        {
                            const auto actual = discovery->qualify(spec);
                            const auto details =
                                install.wstring() + L" - " +
                                std::wstring(actual.diagnostic.begin(), actual.diagnostic.end());
                            Assert::IsTrue(actual.eligibility == expected, details.c_str());
                        }
                    }
                }
            }

            Logger::WriteMessage((install.wstring() + L" metadata matrix verified").c_str());
        }

        Assert::IsTrue(native.snapshot() == native_before);
        Assert::IsTrue(content.snapshot() == content_before);
    }
};
} // namespace tests
