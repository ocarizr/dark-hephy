#include "adapter_internals.hpp"
#include <CppUnitTest.h>
#include <chrono>
#include <fstream>
#include <result/throwing_boundary.hpp>
#include <stdexcept>
#include <type_traits>
#include <unreal/adapter.hpp>
#include <unreal/environment.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
namespace
{
using dh::Capability;
using dh::UnrealBuildIdentity;
using dh::UnrealDistribution;
using dh::UnrealEnvironmentPlatform;
using dh::environment::RequirementId;
using dh::environment::RequirementKind;
using dh::environment::ResolvedEnvironment;
using dh::environment::Version;
using dh::environment::VersionConstraint;

constexpr auto launcher = UnrealDistribution::EpicLauncher;
constexpr auto win64 = UnrealEnvironmentPlatform::Win64;
constexpr UnrealBuildIdentity ue58{launcher, {5, 8, 4}, 58902052, "55116800"};
const RequirementId compiler{RequirementKind::tool, "msvc"};
const RequirementId sdk{RequirementKind::sdk, "windows_sdk"};
const RequirementId editor{RequirementKind::tool, "unreal_editor"};
const RequirementId automation_tool{RequirementKind::tool, "unreal_automation_tool"};
const RequirementId dotnet{RequirementKind::tool, "unreal_dotnet"};
const RequirementId pak{RequirementKind::tool, "unreal_pak"};
namespace fs = std::filesystem;

struct ProbeFixture
{
    fs::path root = fs::temp_directory_path() /
                    ("darkhephy-unreal-probe-" +
                     std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    ~ProbeFixture()
    {
        std::error_code error;
        fs::remove_all(root, error);
    }

    void write(const fs::path &path, std::string_view content = "probe fixture") const
    {
        fs::create_directories(path.parent_path());
        std::ofstream stream(path);
        stream << content;
    }
};

void write_netfx(const ProbeFixture &fixture, const fs::path &root)
{
    for (const auto *file : {"Include/um/mscoree.h", "Include/um/metahost.h", "Lib/um/x64/mscoree.lib"})
    {
        fixture.write(root / file);
    }
}
} // namespace

TEST_CLASS(UnrealEnvironmentTests)
{
  public:
    TEST_METHOD(ResolvesExactAuditedWin64BuildAndToolchainPins)
    {
        struct Case
        {
            UnrealBuildIdentity build;
            Version compiler_family;
            VersionConstraint dotnet_bundle;
        };

        const auto dotnet6 = VersionConstraint::exact({6, 0, 302});
        const auto dotnet8 = VersionConstraint::exact({8, 0, 300});
        const Case cases[]{
            {{launcher, {5, 3, 2}, 29314046, "27405482"}, {14, 36, 32532}, dotnet6},
            {{launcher, {5, 4, 4}, 35576357, "33043543"}, {14, 38, 33130}, dotnet6},
            {{launcher, {5, 5, 4}, 40574608, "37670630"}, {14, 52, 36815}, dotnet8},
            {{launcher, {5, 6, 1}, 44394996, "43139311"}, {14, 52, 36815}, dotnet8},
            {{launcher, {5, 7, 4}, 51494982, "47537391"},
             {14, 44, 35207},
             VersionConstraint::exact({8, 0, 412})},
            {ue58, {14, 50, 35717}, {}},
            {{launcher, {5, 9, 0}, 61469031, "61469031"},
             {14, 50, 35717},
             VersionConstraint::exact({10, 0, 203})},
        };
        constexpr Capability capabilities[]{Capability::Packaging, Capability::PackageSceneSelection,
                                            Capability::PackageBootScene, Capability::StrictPackage};
        const auto sdk_pin = VersionConstraint::exact({10, 0, 26100, 0});
        for (const auto &test : cases)
        {
            const auto result = dh::legacy::value_or_throw(
                dh::resolve_unreal_environment(test.build, win64, win64, capabilities));
            Assert::AreEqual(2u, result.recipe_version);
            const auto &requirements = std::get<ResolvedEnvironment>(result.requirements);
            Assert::AreEqual(size_t{6}, requirements.size());
            Assert::IsTrue(requirements.at(compiler).versions ==
                           VersionConstraint::exact(test.compiler_family));
            Assert::IsTrue(requirements.at(sdk).versions == sdk_pin);
            Assert::IsTrue(requirements.at(dotnet).versions == test.dotnet_bundle);
            Assert::IsTrue(requirements.contains(editor) && requirements.contains(automation_tool) &&
                           requirements.contains(pak));
        }
    }

    TEST_METHOD(ValidationRequiresEachLaunchToolWithoutTheDotnetSdk)
    {
        using dh::environment::InspectionState;
        constexpr Capability capabilities[]{Capability::AssetValidation};
        const auto resolution = dh::legacy::value_or_throw(dh::resolve_unreal_environment(
            dh::legacy::value_or_throw(dh::qualified_unreal_identity(dh::QualifiedUnrealBuild::ue53)), win64,
            win64, capabilities));
        const auto &requirements = std::get<ResolvedEnvironment>(resolution.requirements);
        Assert::IsTrue(resolution.dotnet_scope == dh::UnrealDotnetScope::Host);
        Assert::IsTrue(requirements.at(dotnet).versions == VersionConstraint{});

        ProbeFixture fixture;
        const std::pair<RequirementId, fs::path> tools[]{
            {editor, fixture.root / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"},
            {automation_tool, fixture.root / "Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll"},
            {dotnet, fixture.root / "Engine/Binaries/ThirdParty/DotNet/6.0.302/windows/dotnet.exe"},
        };
        const auto inspect = [&](const RequirementId &id) {
            const auto &required = requirements.at(id).versions;
            return dh::environment::inspect(
                       required,
                       dh::observe_unreal_requirement(fixture.root, id, required, resolution.dotnet_scope))
                .state;
        };
        for (const auto &[id, path] : tools)
        {
            Assert::IsTrue(inspect(id) == InspectionState::missing);
            fixture.write(path);
            Assert::IsTrue(inspect(id) == InspectionState::satisfied);
        }

        const auto available = dh::locate(fixture.root, dh::HostTarget::Windows);
        Assert::IsTrue(available && available.value_if()->dotnet == tools[2].second);
        for (const auto &[id, path] : tools)
        {
            fs::remove(path);
            Assert::IsTrue(inspect(id) == InspectionState::missing);
            const auto missing = dh::locate(fixture.root, dh::HostTarget::Windows);
            Assert::IsTrue(missing.error_if() && missing.error_if()->code == dh::ErrorCode::Unavailable);
            fixture.write(path);
        }
    }

    TEST_METHOD(BundledDotnetProbeReadsInstalledSdkVersionWithoutRunningIt)
    {
        using dh::environment::InspectionState;
        ProbeFixture fixture;
        const auto host = fixture.root / "Engine/Binaries/ThirdParty/DotNet/10.0/win-x64";
        const auto sdk_directory = host / "sdk/10.0.203";
        fs::create_directories(sdk_directory);
        const auto payload = sdk_directory / "dotnet.dll";
        constexpr Version expected{10, 0, 203};
        const auto required = VersionConstraint::exact(expected);
        const auto inspect = [&] {
            return dh::environment::inspect(required,
                                            dh::observe_unreal_requirement(fixture.root, dotnet, required));
        };
        std::ofstream(host / "dotnet.exe") << "sample host";
        Assert::IsTrue(inspect().state == InspectionState::missing);
        std::ofstream(payload) << "sample sdk";
        const auto satisfied = inspect();
        Assert::IsTrue(satisfied.state == InspectionState::satisfied &&
                       satisfied.detected.version == expected);
        const auto wrong = VersionConstraint::exact({10, 0, 204});
        Assert::IsTrue(
            dh::environment::inspect(wrong, dh::observe_unreal_requirement(fixture.root, dotnet, wrong))
                .state == InspectionState::incompatible);
        fs::create_directories(host / "sdk/10.0.204");
        std::ofstream(host / "sdk/10.0.204/dotnet.dll") << "second sdk";
        Assert::IsTrue(inspect().state == InspectionState::undetectable);
    }

    TEST_METHOD(ScopesRequirementsToWorkflowCapabilities)
    {
        for (const auto capability : {Capability::AssetValidation, Capability::AutomationTests})
        {
            const auto result = dh::legacy::value_or_throw(
                dh::resolve_unreal_environment(ue58, win64, win64, std::span(&capability, 1)));
            const auto &requirements = std::get<ResolvedEnvironment>(result.requirements);
            Assert::AreEqual(size_t{3}, requirements.size());
            Assert::IsTrue(requirements.contains(editor) && requirements.contains(automation_tool) &&
                           requirements.contains(dotnet));
        }

        for (const auto capability : {Capability::EditorBuild, Capability::Compilation})
        {
            const auto build = dh::legacy::value_or_throw(
                dh::resolve_unreal_environment(ue58, win64, win64, std::span(&capability, 1)));
            const auto &build_requirements = std::get<ResolvedEnvironment>(build.requirements);
            Assert::AreEqual(size_t{5}, build_requirements.size());
            Assert::IsTrue(build_requirements.contains(compiler) && build_requirements.contains(sdk) &&
                           build_requirements.contains(editor) &&
                           build_requirements.contains(automation_tool) &&
                           build_requirements.contains(dotnet));
        }

        const auto empty = dh::legacy::value_or_throw(dh::resolve_unreal_environment(ue58, win64, win64, {}));
        Assert::IsTrue(std::get<ResolvedEnvironment>(empty.requirements).empty());

        constexpr Capability mixed[]{Capability::AssetValidation, Capability::EditorBuild,
                                     Capability::Packaging, Capability::Packaging};
        const auto combined =
            dh::legacy::value_or_throw(dh::resolve_unreal_environment(ue58, win64, win64, mixed));
        Assert::IsTrue(std::get<ResolvedEnvironment>(combined.requirements).at(compiler).sources.size() == 1);
    }

    TEST_METHOD(PinnedSourceIdentityKeepsItsQualifiedRevision)
    {
        const auto identity =
            dh::legacy::value_or_throw(dh::qualified_unreal_identity(dh::QualifiedUnrealBuild::ue59_source));
        Assert::IsTrue(identity.distribution == UnrealDistribution::Source);
        Assert::IsTrue(identity.version == dh::environment::Version{5, 9, 0});
        Assert::AreEqual(0u, identity.changelist);
        Assert::IsTrue(identity.source_revision.hex == "3eff67728f3af055923319b71972e86b39cc77bd");
        static_assert(!std::is_convertible_v<std::string_view, decltype(identity.source_revision)>);
        Assert::IsTrue(dh::unreal_detail::source_package_label() ==
                       "Epic source Unreal 5.9.0 CL 0 / Git 3eff67728f3af055923319b71972e86b39cc77bd");
    }

    TEST_METHOD(RejectsUnqualifiedIdentityAndHostOrTarget)
    {
        constexpr UnrealBuildIdentity mismatches[]{
            {launcher, {5, 8, 5}, 58902052, "55116800"},
            {launcher, {5, 8, 4}, 58902053, "55116800"},
            {launcher, {5, 8, 4}, 58902052, "different"},
            {dh::UnrealDistribution::Source, {5, 8, 4}, 58902052, "55116800"},
            {dh::UnrealDistribution::Unknown, {5, 8, 4}, 58902052, "55116800"},
            {launcher, {5, 9, 0}, 60738873, "60738873"},
            {launcher, {5, 9, 0}, 60738873, "60738873", 2},
            {launcher, {5, 9, 0}, 61469031, "60738873"},
            {dh::UnrealDistribution::Source, {5, 9, 0}, 0, ""},
            {dh::UnrealDistribution::Source, {5, 9, 0}, 0, "", {}, {"different"}},
        };
        for (const auto &build : mismatches)
        {
            Assert::ExpectException<std::invalid_argument>(
                [&] { dh::legacy::value_or_throw(dh::resolve_unreal_environment(build, win64, win64, {})); });
        }

        for (const auto platform :
             {UnrealEnvironmentPlatform::Linux, UnrealEnvironmentPlatform::MacOS,
              UnrealEnvironmentPlatform::WindowsArm64, UnrealEnvironmentPlatform::Unknown})
        {
            Assert::ExpectException<std::invalid_argument>([&] {
                dh::legacy::value_or_throw(dh::resolve_unreal_environment(ue58, platform, win64, {}));
            });
            Assert::ExpectException<std::invalid_argument>([&] {
                dh::legacy::value_or_throw(dh::resolve_unreal_environment(ue58, win64, platform, {}));
            });
        }
    }

    TEST_METHOD(SourceRecipeChecksServicedCompilerAndSdkRanges)
    {
        constexpr UnrealBuildIdentity source{
            UnrealDistribution::Source, {5, 9, 0}, 0, "", {}, {"3eff67728f3af055923319b71972e86b39cc77bd"}};
        constexpr Capability compile[]{Capability::Compilation};
        const auto resolution =
            dh::legacy::value_or_throw(dh::resolve_unreal_environment(source, win64, win64, compile));
        Assert::AreEqual(2u, resolution.recipe_version);
        Assert::IsTrue(resolution.distribution == UnrealDistribution::Source);
        const auto &requirements = std::get<ResolvedEnvironment>(resolution.requirements);
        const auto &compiler_version = requirements.at(compiler).versions;
        Assert::IsFalse(compiler_version.accepts({14, 50, 35722}));
        Assert::IsTrue(compiler_version.accepts({14, 50, 35723}));
        Assert::IsTrue(compiler_version.accepts({14, 50, 35739}));
        Assert::IsFalse(compiler_version.accepts({14, 51, 0}));
        const auto &sdk_version = requirements.at(sdk).versions;
        Assert::IsFalse(sdk_version.accepts({10, 0, 22000}));
        Assert::IsTrue(sdk_version.accepts({10, 0, 22621}));
        Assert::IsTrue(sdk_version.accepts({10, 0, 26100}));
        Assert::IsFalse(requirements.contains(editor));
        Assert::IsFalse(requirements.contains(automation_tool));
        Assert::IsFalse(requirements.contains(pak));

        constexpr Capability build_editor[]{Capability::EditorBuild};
        const auto editor_resolution =
            dh::legacy::value_or_throw(dh::resolve_unreal_environment(source, win64, win64, build_editor));
        const auto &editor_requirements = std::get<ResolvedEnvironment>(editor_resolution.requirements);
        Assert::IsTrue(editor_requirements.contains(automation_tool));
        Assert::IsFalse(editor_requirements.contains(editor));

        auto different = source;
        different.changelist = 1;
        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::legacy::value_or_throw(dh::resolve_unreal_environment(different, win64, win64, {})); });
    }

    TEST_METHOD(NetFxObservesPreferredAutoSdkThenPreferredRegistryBeforeNumericFallback)
    {
        using namespace dh::unreal_detail;
        using enum dh::environment::ObservationState;
        const ProbeFixture fixture;
        const auto auto_sdk = fixture.root / "sdk";
        const auto kits = auto_sdk / "HostWin64/Win64/Windows Kits/NETFXSDK";
        const auto registered = fixture.root / "registered";
        write_netfx(fixture, kits / "4.8.1");
        write_netfx(fixture, registered);
        std::map<std::string_view, fs::path> paths{
            {"4.8", registered}, {"4.8.10", registered}, {"4.8.2", registered}};
        std::vector<std::string> keys{"4.8", "4.8.10", "4.8.2", "v99.0", "2147483648.0"};
        const NetFxRegistry registry{
            [&] { return dh::Result<std::vector<std::string>>::success(keys); },
            [&](auto version) -> dh::Result<std::optional<NetFxRegistration>> {
                const auto find = paths.find(version);
                return dh::Result<std::optional<NetFxRegistration>>::success(
                    find == paths.end() ? std::nullopt
                                        : std::optional{NetFxRegistration{find->second, "fixture registry"}});
            }};
        const auto inspect = [&] { return inspect_netfx_sdk(auto_sdk, registry); };
        Assert::IsTrue(inspect().version == Version{4, 8, 10});
        paths.emplace("4.6", registered);
        paths.emplace("4.6.1", registered);
        Assert::IsTrue(inspect().version == Version{4, 6, 1});
        write_netfx(fixture, kits / "4.6");
        Assert::IsTrue(inspect().version == Version{4, 6});
        fixture.write(kits / "4.6.2/Include/um/mscoree.h");
        const auto broken = inspect();
        Assert::IsTrue(broken.state == undetectable && broken.version == Version{4, 6, 2});
        Assert::IsTrue(broken.detail.find("metahost.h") != std::string::npos);
        write_netfx(fixture, kits / "4.6.2");
        Assert::IsTrue(inspect().state == present && inspect().version == Version{4, 6, 2});

        paths.emplace("4.6.2", fixture.root / "stale registry path");
        const auto handoff = inspect_netfx_sdk({}, registry);
        Assert::IsTrue(handoff.state == undetectable && handoff.version == Version{4, 6, 2});
        paths.erase("4.6.2");
        paths.erase("4.6.1");
        paths.erase("4.6");
        keys.push_back("4.9");
        Assert::IsTrue(inspect_netfx_sdk({}, registry).state == undetectable);
    }

    TEST_METHOD(NetFxColdAndRuntimeOnlyAreMissingWhileIncompleteAndIncompatibleAreBlocked)
    {
        using namespace dh::unreal_detail;
        using enum dh::environment::InspectionState;
        const ProbeFixture fixture;
        const auto sdk_root = fixture.root / "sdk";
        const auto minimum = VersionConstraint::at_least(Version{4, 6});
        std::vector<std::string> keys;
        std::optional<NetFxRegistration> registration;
        const NetFxRegistry registry{[&] { return dh::Result<std::vector<std::string>>::success(keys); },
                                     [&](auto version) {
                                         return dh::Result<std::optional<NetFxRegistration>>::success(
                                             version == "4.8" ? registration : std::nullopt);
                                     }};
        const auto inspect = [&] {
            return dh::environment::inspect(minimum, inspect_netfx_sdk({}, registry));
        };
        fixture.write(fixture.root / "Microsoft.NET/Framework64/v4.0.30319/clr.dll");
        write_netfx(fixture, sdk_root);
        Assert::IsTrue(inspect().state == missing);
        keys = {"4.8"};
        Assert::IsTrue(inspect().state == missing);
        keys = {"4.5.2"};
        const NetFxRegistry legacy{[&] { return dh::Result<std::vector<std::string>>::success(keys); },
                                   [&](auto version) -> dh::Result<std::optional<NetFxRegistration>> {
                                       return dh::Result<std::optional<NetFxRegistration>>::success(
                                           version == "4.5.2"
                                               ? std::optional{NetFxRegistration{sdk_root, "legacy registry"}}
                                               : std::nullopt);
                                   }};
        Assert::IsTrue(dh::environment::inspect(minimum, inspect_netfx_sdk({}, legacy)).state ==
                       incompatible);
        keys = {"4.8"};
        registration = NetFxRegistration{sdk_root, "fixture registry"};
        fs::remove(sdk_root / "Lib/um/x64/mscoree.lib");
        fixture.write(sdk_root / "Lib/um/x86/mscoree.lib");
        Assert::IsTrue(inspect().state == undetectable);
        fixture.write(sdk_root / "Lib/um/x64/mscoree.lib");
        Assert::IsTrue(inspect().state == satisfied);
    }

    TEST_METHOD(UsesInjectedGitAndAttestedPerforceEngineIdentity)
    {
        ProbeFixture fixture;
        fixture.write(fixture.root / "Engine/Build/Build.version",
                      R"({"MajorVersion":5,"MinorVersion":9,"PatchVersion":0,"Changelist":0})");
        fixture.write(fixture.root / "Engine/Source/Programs/UnrealBuildTool/UnrealBuildTool.csproj",
                      "<Project/>");
        const auto git_source =
            +[](dh::source_control::EngineQuery query) -> dh::Result<dh::source_control::EngineSource> {
            return dh::Result<dh::source_control::EngineSource>::success(
                dh::source_control::EngineSource{std::string(query.pinned_revision.hex), {}});
        };
        const auto perforce =
            +[](dh::source_control::EngineQuery query) -> dh::Result<dh::source_control::EngineSource> {
            const std::string revision(query.pinned_revision.hex);
            return dh::Result<dh::source_control::EngineSource>::success(dh::source_control::EngineSource{
                revision, dh::source_control::EngineImport{revision, 42, std::string(64, 'a')}});
        };
        const auto wrong =
            +[](dh::source_control::EngineQuery) -> dh::Result<dh::source_control::EngineSource> {
            return dh::Result<dh::source_control::EngineSource>::success(
                dh::source_control::EngineSource{std::string(40, '0'), {}});
        };
        constexpr auto host = dh::HostTarget::Windows;
        const auto git = dh::inspect_unreal_engine(fixture.root, host, git_source);
        Assert::IsTrue(dh::matches_unreal_source_recipe(git));
        Assert::IsFalse(git.perforce_import.has_value());

        const auto imported = dh::inspect_unreal_engine(fixture.root, host, perforce);
        Assert::IsTrue(dh::matches_unreal_source_recipe(imported));
        Assert::IsTrue(imported.perforce_import && imported.perforce_import->change == 42);
        Assert::IsFalse(
            dh::matches_unreal_source_recipe(dh::inspect_unreal_engine(fixture.root, host, wrong)));
        Assert::IsFalse(dh::matches_unreal_source_recipe(dh::inspect_unreal_engine(fixture.root, host)));
        const auto unavailable = +[](dh::source_control::EngineQuery) {
            return dh::Result<dh::source_control::EngineSource>::failure(
                {dh::ErrorCode::IoFailure, "Cannot inspect fixture engine metadata"});
        };
        const auto failed = dh::inspect_unreal_engine(fixture.root, host, unavailable);
        Assert::IsTrue(failed.source_blocker == "Cannot inspect fixture engine metadata");
        Assert::IsFalse(dh::matches_unreal_source_recipe(failed));

        const dh::UnrealOperationPorts ports({.engine_source = perforce});
        const auto observed = ports.probe({fixture.root, host, true});
        using dh::engine::Status;
        Assert::IsTrue(observed.identity.revision == imported.source_revision);
        Assert::IsTrue(observed.eligibility(Capability::PackageIoStore) == Status::Ready);
        Assert::IsTrue(observed.eligibility(Capability::Packaging) == Status::Blocked);
        Assert::IsFalse(fs::exists(fixture.root / "Engine/Binaries"));
    }
};
} // namespace tests
