#include "darkhephy/perforce/perforce_source.hpp"
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "src/unreal/private/unreal_detail.hpp"
#include <CppUnitTest.h>
#include <Windows.h>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh::artifacts::testing
{
struct ProductFixture
{
    static VerifiedProduct verified(const Manifest &manifest, const std::filesystem::path &stage)
    {
        return {manifest, stage, false, {}};
    }
};
} // namespace dh::artifacts::testing

namespace tests
{
namespace
{
dh::artifacts::ZipExport export_perforce_fixture(const std::filesystem::path &directory,
                                                 const std::filesystem::path &filename, std::string_view text)
{
    using namespace dh;
    namespace fs = std::filesystem;
    const auto payload = directory / "payload";
    fs::create_directories(payload);
    std::ofstream file(payload / "application.dll", std::ios::binary);
    file << text;
    file.close();
    const artifacts::Manifest manifest{artifacts::ToolBundle{},
                                       {},
                                       {{"application.dll", artifacts::measure(payload / "application.dll")}},
                                       {},
                                       path_utf8(filename.stem())};
    const auto product = artifacts::testing::ProductFixture::verified(manifest, payload);
    return artifacts::export_zip(product, directory / "exports");
}

const char *required_environment(const char *name)
{
    const auto *value = std::getenv(name);
    Assert::IsTrue(value && *value, dh::from_utf8(std::string("Blocked: Set ") + name).c_str());
    return value;
}
} // namespace

TEST_CLASS(UnrealTests)
{
  public:
    TEST_METHOD(UgsEditorPayloadIncludesPythonPluginScriptsOnlyInItsRuntimeContent)
    {
        using dh::unreal_detail::ugs_editor_payload_path;
        const std::filesystem::path project("Game");
        const std::filesystem::path plugin("Engine/Plugins/Experimental/PythonScriptPlugin");
        const auto scripts = plugin / "Content/Python";
        Assert::IsTrue(ugs_editor_payload_path(scripts / "init_unreal.py", project));
        Assert::IsTrue(ugs_editor_payload_path(scripts / "_unreal_content_lifecycle.py", project));
        Assert::IsTrue(ugs_editor_payload_path(scripts / "package/helpers.py", project));
        Assert::IsFalse(ugs_editor_payload_path(scripts / "__pycache__/helpers.pyc", project));
        Assert::IsFalse(ugs_editor_payload_path(scripts / "Private/helpers.py", project));
        Assert::IsFalse(ugs_editor_payload_path(plugin / "Source/Python/helper.py", project));
        Assert::IsFalse(ugs_editor_payload_path("Engine/Plugins/Other/Content/Python/helper.py", project));
    }

    TEST_METHOD(UgsArchiveConfigurationPreservesSettingsAndIsIdempotent)
    {
        using namespace dh::source_control;
        constexpr auto project = "//Depot/Main/Game/Game.uproject";
        constexpr auto archive = "//Depot/Binaries/Editor.zip";
        constexpr auto before = "\xef\xbb\xbf[Options]\r\nVersionToLastCodeChange=true\r\n";
        const auto proposed = configure_ugs_archive(before, project, archive, UgsArchiveSyntax::Modern);
        Assert::IsTrue(proposed.starts_with(before));
        Assert::IsTrue(proposed.find("+Archives=(Name=\"Editor\", Type=\"Editor\", "
                                     "DepotPath=\"//Depot/Binaries/Editor.zip\")") != std::string::npos);
        Assert::AreEqual(proposed, configure_ugs_archive(proposed, project, archive));
        Assert::ExpectException<std::invalid_argument>(
            [&] { configure_ugs_archive(proposed, project, "//Depot/Binaries/Other.zip"); });
    }

    TEST_METHOD(UgsArchiveConfigurationRejectsDuplicateAndMisplacedEditorChannels)
    {
        using namespace dh::source_control;
        constexpr auto project = "//Depot/Main/Game/Game.uproject";
        constexpr auto archive = "//Depot/Binaries/Editor.zip";
        constexpr auto legacy = "[//Depot/Main/Game/Game.uproject]\n"
                                "ZippedBinariesPath=//Depot/Binaries/Editor.zip\n";
        Assert::AreEqual(std::string(legacy), configure_ugs_archive(legacy, project, archive));
        Assert::ExpectException<std::invalid_argument>([&] {
            configure_ugs_archive(std::string(legacy) +
                                      "+Archives=(Name=Editor, DepotPath=//Depot/Binaries/Editor.zip)\n",
                                  project, archive);
        });
        Assert::ExpectException<std::invalid_argument>(
            [&] { configure_ugs_archive(legacy, "//Depot/Other/Game/Game.uproject", archive); });
    }

    TEST_METHOD(PerforceArchivePublicationCommitsAndReusesRealServerRevisions)
    {
        const auto *test_root = std::getenv("DARKHEPHY_TEST_P4_PUBLICATION_ROOT");
        if (!test_root || !*test_root)
        {
            Assert::Fail(L"[DarkHephy qualification skipped] Set DARKHEPHY_TEST_P4_PUBLICATION_ROOT through "
                         L"the Perforce qualification.");
        }

        using namespace dh;
        namespace fs = std::filesystem;
        const bool fail_submit = std::getenv("DARKHEPHY_TEST_P4_FAIL_SUBMIT") != nullptr;
        const bool tampered = std::getenv("DARKHEPHY_TEST_P4_TAMPERED") != nullptr;
        auto root = from_utf8(test_root);
        if (fail_submit || tampered)
        {
            root /= fail_submit ? "failed-attempt" : "tampered";
        }

        const std::string depot = required_environment("DARKHEPHY_P4_PUBLISH_PATH");
        const auto publisher_root = from_utf8(required_environment("DARKHEPHY_P4_PUBLISH_ROOT"));
        const auto filename = from_utf8(depot.substr(depot.rfind('/') + 1));
        const auto first = export_perforce_fixture(
            root / "first", filename, fail_submit ? "retained interrupted build" : "first studio build");
        const artifacts::ArchiveVersion initial{
            10, filename == "Editor.zip" ? std::optional<std::int64_t>(12) : std::nullopt,
            artifacts::sha256(depot), artifacts::sha256("first inputs")};
        if (fail_submit)
        {
            Assert::ExpectException<std::runtime_error>(
                [&] { source_control::publish_archive(depot, first, initial, root / "posted"); });
            return;
        }

        if (tampered)
        {
            try
            {
                source_control::publish_archive(depot, first, initial, root / "posted");
            }
            catch (const std::runtime_error &error)
            {
                Assert::IsTrue(std::string_view(error.what()).find("readback differs") !=
                               std::string_view::npos);
                return;
            }

            Assert::Fail(L"A valid-looking description must not authorize different depot bytes");
        }

        const auto next = export_perforce_fixture(root / "next", filename, "second studio build");
        const auto conflict = export_perforce_fixture(root / "rebuild", filename,
                                                      "same inputs, different reproducible-build bytes");
        auto newer = initial;
        newer.code_change = 11;
        newer.inputs_sha256 = artifacts::sha256("next inputs");
        Assert::ExpectException<std::invalid_argument>([&] {
            source_control::publish_archive(depot + "-outside.zip", first, initial, root / "denied");
        });

        try
        {
            const auto posted = source_control::publish_archive(depot, first, initial, root / "posted");
            Assert::IsTrue(posted.find("\"revision\":1") != posted.npos);
            const auto recovered = root / "failed-attempt/first/exports" / filename;
            const auto expected_first = fs::exists(recovered) ? artifacts::measure(recovered) : first.archive;
            Assert::IsTrue(posted.find(expected_first.sha256) != posted.npos);
            const auto lock =
                CreateFileW((publisher_root / ".darkhephy-publisher.lock").c_str(), GENERIC_READ, 0, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            Assert::IsTrue(lock != INVALID_HANDLE_VALUE);
            bool refused_busy_client = false;
            try
            {
                source_control::publish_archive(depot, conflict, initial, root / "contender");
            }
            catch (const std::runtime_error &error)
            {
                refused_busy_client =
                    std::string_view(error.what()).find("already in use") != std::string_view::npos;
            }

            CloseHandle(lock);
            Assert::IsTrue(refused_busy_client);
            auto reuse_version = initial;
            if (reuse_version.project_change)
            {
                ++*reuse_version.project_change;
            }
            else
            {
                ++reuse_version.code_change;
            }

            const auto replay =
                source_control::publish_archive(depot, conflict, reuse_version, root / "replay");
            Assert::IsTrue(replay.find("\"reused\":true") != replay.npos);
            Assert::IsTrue(replay.find(expected_first.sha256) != replay.npos);
            auto changed = initial;
            changed.inputs_sha256 = newer.inputs_sha256;
            Assert::ExpectException<std::invalid_argument>(
                [&] { source_control::publish_archive(depot, conflict, changed, root / "conflict"); });
            const auto updated = source_control::publish_archive(depot, next, newer, root / "updated");
            Assert::IsTrue(updated.find("\"revision\":2") != updated.npos);
            Assert::IsTrue(updated.find(next.archive.sha256) != updated.npos);
            Assert::ExpectException<std::invalid_argument>(
                [&] { source_control::publish_archive(depot, first, initial, root / "stale"); });
        }
        catch (const std::runtime_error &error)
        {
            Logger::WriteMessage(error.what());
            throw;
        }
    }

    TEST_METHOD(PerforceUgsApplicationSourceUsesOnlyReviewedStudioInputs)
    {
        const auto *output = std::getenv("DARKHEPHY_TEST_UGS_SOURCE_OUTPUT");
        if (!output || !*output)
        {
            Assert::Fail(L"[DarkHephy qualification skipped] Set DARKHEPHY_TEST_UGS_SOURCE_OUTPUT through "
                         L"the UGS source qualification.");
        }

        using namespace dh;
        const auto directory = from_utf8(output);
        const auto workspace = from_utf8(required_environment("DARKHEPHY_P4_ROOT"));
        constexpr source_control::GitRevisionView revision{"3eff67728f3af055923319b71972e86b39cc77bd"};
        if (std::getenv("DARKHEPHY_TEST_UGS_BAD_PIN"))
        {
            Assert::ExpectException<std::runtime_error>(
                [&] { source_control::materialize_ugs_application(workspace, revision); });
            return;
        }

        const auto evidence = source_control::materialize_ugs_application(workspace, revision, directory);
        std::ofstream report(directory / "source-evidence.txt", std::ios::binary);
        report.exceptions(std::ios::badbit | std::ios::failbit);
        report << evidence.change << '\n'
               << evidence.inputs_sha256 << '\n'
               << evidence.channel_sha256 << '\n';
        report.close();
    }

    TEST_METHOD(ReviewedEditorAndPrototypeRulesKeepRuntimeAssetsOutOfFindings)
    {
        const dh::content::Policy policy{.editor_content = dh::content::Severity::Report};
        for (const auto *package : {"/Engine/BasicShapes/Cube", "/Engine/BasicShapes/Sphere",
                                    "/Engine/EditorMeshes/EditorSphere", "/Engine/EditorResources/Icon"})
        {
            Assert::IsTrue(dh::unreal_content_findings(policy, package).size() == 1);
        }

        for (const auto *package : {"/Engine/EngineMaterials/DefaultMaterial", "/Engine/EngineMeshes/Sphere",
                                    "/Engine/BasicShapesExtra/Cube", "/Game/BasicShapes/Cube"})
        {
            Assert::IsTrue(dh::unreal_content_findings(policy, package).empty());
        }
    }

    TEST_METHOD(StrictComparisonRequiresEveryUnexpectedIdToBeExplainedAndEveryRequiredIdPresent)
    {
        const dh::ExpectedPackages expected{{"/game/map", {"Selected scene", true}},
                                            {"/game/dependency", {"Required dependency", true}}};
        const std::set<std::string> explained{"/engine/basicshapes/cube"};
        const auto reported =
            dh::compare_packages(expected, {"/game/map", "/game/dependency", "/engine/basicshapes/cube"});
        Assert::IsFalse(reported.verified());
        Assert::IsTrue(reported.verified(explained));
        Assert::IsTrue(reported.unexpected == explained);
        Assert::IsFalse(
            dh::compare_packages(expected, {"/game/map", "/engine/basicshapes/cube"}).verified(explained));
        Assert::IsFalse(dh::compare_packages(expected, {"/game/map", "/game/dependency",
                                                        "/engine/basicshapes/cube", "/game/unrelated"})
                            .verified(explained));
    }

    TEST_METHOD(UnlistedMapsAreDetectedEvenWhenExpectedAsDependencies)
    {
        const dh::PackageReasons scenes{{"/game/maps/menu", "Selected menu"},
                                        {"/game/maps/level1", "Selected level"}};
        const dh::ExpectedPackages expected{{"/game/maps/test", {"Source package dependency", true}}};
        const dh::PakPackage map{"Project/Content/Maps/Test.umap", true};
        const dh::PakPackage asset{"Project/Content/Test.uasset", false};
        Assert::IsTrue(dh::compare_packages(expected, {"/game/maps/test"}).verified());
        Assert::IsTrue(dh::is_unlisted_map("/game/maps/test", map, scenes));
        Assert::IsTrue(dh::is_unlisted_map("/game/maps/level10", map, scenes));
        Assert::IsTrue(dh::is_unlisted_map("/plugin/maps/tutorial", map, scenes));
        Assert::IsTrue(dh::is_unlisted_map("/engine/maps/template", map, scenes));
        Assert::IsFalse(dh::is_unlisted_map("/engine/maps/entry", map, scenes));
        Assert::IsFalse(dh::is_unlisted_map("/game/maps/menu", map, scenes));
        Assert::IsFalse(dh::is_unlisted_map("/game/maps/level1", map, scenes));
        Assert::IsFalse(dh::is_unlisted_map("/game/test", asset, scenes));
    }

    TEST_METHOD(IoStoreAndPakAgreeOnPluginMountAndMapIdentity)
    {
        const std::string entry = "Engine/Plugins/Runtime/Waves/Content/Maps/Quay.umap";
        const auto pak =
            dh::parse_pak_listing("LogPakFile: Display: Listing x.pak with mount point \"../../../\"\n"
                                  "LogPakFile: Display: \"" +
                                      entry +
                                      "\" offset: 0\n"
                                      "LogPakFile: Display: 1 files (9 bytes)\n",
                                  "Harbor");
        const auto io =
            std::string(dh::io_store_listing_header) +
            "\n"
            "0, 010203040506070800000006, 0x807060504030201, , <ContainerHeader>, Harbor-Windows, "
            "0, 0, 1, 1, 0x1111111111111111111111111111111111111111, ContainerHeader, , Harbor, "
            "Windows, Base, Installed, 0, 0\n"
            "1, 010203040506070800000001, 0x807060504030201, /Waves/Maps/Quay, ../../../" +
            entry +
            ", Harbor-Windows, 9, 512, 9, 9, 0x1111111111111111111111111111111111111111, "
            "ExportBundleData, , Harbor, Windows, Base, Installed, 1, 0\n";
        const std::array<std::uint64_t, 2> partitions{1, 9};
        const auto packages = dh::parse_io_store_listing(io, "Harbor", "Harbor-Windows", 2, partitions);
        Assert::IsTrue(pak.at("/waves/maps/quay").map && packages.at("/waves/maps/quay").map);
        const auto policy = std::get<dh::content::Policy>(dh::content::normalize_policy(
            {.restricted_content = dh::content::Severity::Report, .restricted_paths = {"/Waves/Maps/"}}));
        for (const auto *inventory : {&pak, &packages})
        {
            const auto findings = dh::unreal_content_findings(policy, inventory->begin()->first);
            Assert::IsTrue(findings.size() == 1 && findings.front().path == "/waves/maps/");
        }

        auto unsafe = io;
        unsafe.replace(unsafe.find(entry), entry.size(), "Engine/Plugins/../Waves/Content/Maps/Quay.umap");
        Assert::ExpectException<std::runtime_error>(
            [&] { dh::parse_io_store_listing(unsafe, "Harbor", "Harbor-Windows", 2, partitions); });
        Assert::ExpectException<std::runtime_error>([&] {
            dh::parse_io_store_listing(io, "Harbor", "Harbor-Windows", 2, std::span(partitions).first(1));
        });
    }

    TEST_METHOD(IoStoreInventoryRequiresActualPackageChunksAndCompleteEvidence)
    {
        const std::string header(dh::io_store_listing_header);
        const std::string row =
            "0, 010203040506070800000001, 0x807060504030201, , ../../../Harbor/Content/Maps/Quay.umap, "
            "pakchunk0-Windows, 0, 0, 9, 9, 0x1111111111111111111111111111111111111111, "
            "ExportBundleData, , pakchunk0, Windows, Base, Installed, 0, 0\n";
        const auto listing =
            header + "\n" + row +
            "1, 010203040506070800000006, 0x807060504030201, , <ContainerHeader>, pakchunk0-Windows, "
            "9, 9, 1, 1, 0x1111111111111111111111111111111111111111, ContainerHeader, , pakchunk0, "
            "Windows, Base, Installed, 0, 9\n";
        const std::vector<std::uint64_t> partitions{10};
        const auto entries =
            dh::parse_io_store_listing(listing, "Harbor", "pakchunk0-Windows", 2, partitions);
        Assert::IsTrue(entries.at("/game/maps/quay").map);
        Assert::ExpectException<std::runtime_error>(
            [&] { dh::parse_io_store_listing(listing, "Harbor", "pakchunk0-Windows", 3, partitions); });
        Assert::ExpectException<std::runtime_error>([&] {
            dh::parse_io_store_listing(listing, "Harbor", "pakchunk0-Windows", 2,
                                       std::array<std::uint64_t, 1>{8});
        });
        Assert::ExpectException<std::runtime_error>(
            [&] { dh::parse_io_store_listing(listing, "Harbor", "pakchunk1-Windows", 2, partitions); });
    }

    TEST_METHOD(ProjectAndArchivePathsAreSingleArguments)
    {
        auto args = dh::package_arguments("My Game/Game.uproject", "My Products", dh::HostTarget::Windows);
        for (std::string arg : {"-project=My Game/Game.uproject", "-archive", "-archivedirectory=My Products",
                                "-platform=Win64"})
        {
            Assert::IsTrue(std::find(args.begin(), args.end(), arg) != args.end());
        }
    }

    TEST_METHOD(BuildArgumentsSelectExactClientAndServerNamesAndNativeSpellings)
    {
        using namespace dh::build;
        const dh::UnrealTools tools{{}, "dotnet", "AutomationTool.dll", "Fixture Engine"};
        const auto check = [&](BuildRole role, BuildConfiguration configuration, dh::HostTarget host,
                               const char *target, const char *platform, const char *config) {
            const dh::ResolvedBuild build{resolve(BuildOperation::Build, {role, configuration}, host),
                                          std::string(target)};
            const auto args = dh::unreal_detail::build_arguments(tools, build, host, "Game Dir/Game.uproject",
                                                                 "Output Dir/manifest.xml");
            Assert::IsTrue(args ==
                           std::vector<std::string>{
                               dh::unreal_detail::utf8(
                                   tools.root / "Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll"),
                               target, platform, config, "-Project=Game Dir/Game.uproject", "-NoUBTMakefiles",
                               "-WaitMutex", "-Manifest=Output Dir/manifest.xml"});
        };
        check(BuildRole::Client, BuildConfiguration::Test, dh::HostTarget::Linux, "Breakwater", "Linux",
              "Test");
        check(BuildRole::Server, BuildConfiguration::Shipping, dh::HostTarget::MacOS, "Lighthouse", "Mac",
              "Shipping");
    }

    TEST_METHOD(ComparesIndependentClosureAndReportsBothDiscrepancies)
    {
        dh::PackageGraph graph{{"/Game/Coast", {"/Game/Material"}},
                               {"/Game/Material", {}},
                               {"/Engine/Startup", {"/Engine/Tex"}},
                               {"/Engine/Tex", {}}};
        const auto expected = dh::expected_packages(graph, {{"/Game/Coast", "selected scene 'harbor'"}},
                                                    {{"/Engine/Startup", "BaseEngine.ini"}});
        const auto complete =
            dh::compare_packages(expected, {"/game/coast", "/game/material", "/engine/tex"});
        Assert::IsTrue(complete.verified());
        const auto mismatch = dh::compare_packages(expected, {"/game/coast", "/engine/other"});
        Assert::IsFalse(mismatch.verified());
        Assert::IsTrue(mismatch.missing == std::set<std::string>{"/game/material"});
        Assert::IsTrue(mismatch.unexpected == std::set<std::string>{"/engine/other"});
        Assert::AreEqual("BaseEngine.ini", expected.at("/engine/startup").reason.c_str());
    }

    TEST_METHOD(RejectsIncompleteSourceEvidenceAndOrphanPakSidecars)
    {
        Assert::ExpectException<std::runtime_error>([] {
            dh::expected_packages({{"/Game/Coast", {"/Game/Missing"}}}, {{"/Game/Coast", "selected"}}, {});
        });
        Assert::ExpectException<std::runtime_error>([] {
            dh::parse_pak_listing("LogPakFile: Display: Listing x.pak with mount point \"../../../\"\n"
                                  "LogPakFile: Display: \"Arbitrary/Content/Coast.uexp\" offset: 0\n"
                                  "LogPakFile: Display: 1 files (0 bytes)\n",
                                  "Arbitrary");
        });
        Assert::ExpectException<std::runtime_error>([] { dh::parse_pak_listing("", "Arbitrary"); });
    }

    TEST_METHOD(RequiresCompleteUncookedAssetRegistryEvidence)
    {
        std::istringstream input("--- begin cacheddependsnodes ---\n"
                                 "\t/game/coast\n\t\thard\n\t\t\t/game/material\n"
                                 "\t\t\t/script/engine\n\t\tsoft\n\t\t\t/engine/texture\n"
                                 "\t/game/material\n\t\treferences\n\t\t\t/game/coast\n"
                                 "\t/engine/texture\n--- end cacheddependsnodes : 3 entries ---\n");
        const auto graph = dh::source_package_graph(input);
        const auto expected = dh::expected_packages(graph, {{"/game/coast", "selected"}}, {});
        Assert::AreEqual(size_t{3}, expected.size());
        Assert::IsTrue(expected.at("/engine/texture").required);
        std::istringstream truncated("--- begin cacheddependsnodes ---\n\t/game/coast\n");
        Assert::ExpectException<std::runtime_error>([&] { dh::source_package_graph(truncated); });
    }

    TEST_METHOD(OnlyAdmitsDocumentedCookListRootsAndDependencyChains)
    {
        constexpr std::string_view log =
            "LogCookList: Display: /Engine/Startup, Instigator: StartupPackage\n"
            "LogCookList: Display: /Engine/Tex, Instigator: /Engine/Startup -> HardDependency\n"
            "LogCookList: Display: /Game/Coast, Instigator: CommandLinePackage\n"
            "LogCookList: Display: /Game/Injected, Instigator: AlwaysCookMap\n"
            "LogCookList: Display: /Game/Extra, Instigator: /Game/Injected -> HardDependency\n"
            "LogCookList: Display: /Engine/Injected, Instigator: AlwaysCookMap\n"
            "LogInit: Display: Success - 0 error(s), 0 warning(s)\n";
        const auto expected = dh::cook_list_packages(log, {{"/game/coast", "selected"}});
        Assert::AreEqual(size_t{3}, expected.size());
        Assert::IsTrue(expected.at("/game/coast").required);
        Assert::IsFalse(expected.at("/engine/tex").required);

        const auto with_injected =
            dh::cook_list_packages(log, {{"/game/coast", "selected"}, {"/game/injected", "selected"}});
        Assert::IsTrue(with_injected.at("/game/injected").required);
        Assert::IsTrue(with_injected.at("/game/extra").required);
        Assert::IsFalse(with_injected.contains("/engine/injected"));
        Assert::ExpectException<std::runtime_error>(
            [&] { dh::cook_list_packages(log, {{"/game/extra", "not a map root"}}); });
    }

    TEST_METHOD(ReadsLegacyCookListDependencyInstigators)
    {
        const auto expected = dh::cook_list_packages(
            "LogCookList: Display: /Engine/Entry, Instigator: CommandLinePackage\n"
            "LogCookList: Display: /Engine/EntryData, Instigator: HardDependency: /Engine/Entry\n"
            "LogCookList: Display: /Engine/Startup, Instigator: StartupPackage\n"
            "LogCookList: Display: /Engine/Tex, Instigator: SoftDependency: /Engine/Startup\n"
            "LogCookList: Display: /Engine/Injected, Instigator: AlwaysCookMap\n"
            "LogCookList: Display: /Engine/Extra, Instigator: HardDependency: /Engine/Injected\n"
            "LogInit: Display: Success - 0 error(s), 0 warning(s)\n",
            {{"/engine/entry", "Installed ServerDefaultMap"}});
        Assert::AreEqual(size_t{4}, expected.size());
        Assert::IsTrue(expected.at("/engine/entrydata").required);
        Assert::IsFalse(expected.at("/engine/tex").required);
    }

    TEST_METHOD(ChecksFirstWorldStartedForPlay)
    {
        constexpr auto coast = "LogWorld: Bringing World /Game/Coast.Coast up for play (max tick rate 0)";
        Assert::IsTrue(dh::package_booted(coast, "/Game/Coast"));
        Assert::IsFalse(dh::package_booted(
            std::string("LogWorld: Bringing World /Game/Other.Other up for play\n") + coast, "/Game/Coast"));
        Assert::IsFalse(
            dh::package_booted("LogWorld: Bringing World /Game/Coast.Coast up for playing", "/Game/Coast"));
    }

    TEST_METHOD(ParsesPakEvidenceForTheActualProjectMount)
    {
        const auto entries = dh::parse_pak_listing(
            "LogPakFile: Display: Listing x.pak with mount point \"../../../Arbitrary/Content/\"\n"
            "LogPakFile: Display: \"Areas/Coast.umap\" offset: 0\n"
            "LogPakFile: Display: \"Areas/Coast.uexp\" offset: 10\n"
            "LogPakFile: Display: 2 files (10 bytes)\n",
            "Arbitrary");
        Assert::IsTrue(entries.contains("/game/areas/coast"));
        Assert::IsTrue(entries.at("/game/areas/coast").map);
    }

    TEST_METHOD(ReadsLegacyUnrealPakMountAndRequiresCompleteEntries)
    {
        const std::string listing = "LogPakFile: Mount point ../../../\n"
                                    "LogPakFile: Display: \"Harbor/Content/Coast.umap\" offset: 0\n"
                                    "LogPakFile: Display: \"Harbor/Content/Coast.uexp\" offset: 10\n"
                                    "LogPakFile: Display: 2 files (10 bytes), (0 filtered bytes).\n";
        const auto legacy = dh::PakListingFormat::LegacyMount;
        const auto packages = dh::parse_pak_listing(listing, "Harbor", legacy);
        Assert::IsTrue(packages.at("/game/coast").map);
        Assert::ExpectException<std::runtime_error>([&] { dh::parse_pak_listing(listing, "Harbor"); });
        Assert::ExpectException<std::runtime_error>(
            [&] { dh::parse_pak_listing(listing.substr(listing.find('\n') + 1), "Harbor", legacy); });
        Assert::ExpectException<std::runtime_error>(
            [&] { dh::parse_pak_listing(listing.substr(0, listing.rfind("LogPakFile")), "Harbor", legacy); });
    }

    TEST_METHOD(UnqualifiedAndUnidentifiedInstallationsNeverAdvertiseStrict)
    {
        for (auto target : {dh::HostTarget::Windows, dh::HostTarget::Linux, dh::HostTarget::MacOS})
        {
            const auto adapter = dh::unreal_package_adapter("absent-unreal-fixture", target);
            Assert::IsTrue(std::find(adapter.capabilities.begin(), adapter.capabilities.end(),
                                     dh::Capability::StrictPackage) == adapter.capabilities.end());
        }
    }

    TEST_METHOD(IncompleteInstallationFailsDiscovery)
    {
        Assert::ExpectException<std::runtime_error>(
            [] { dh::locate("absent-unreal-fixture", dh::current_host_target()); });
    }

    TEST_METHOD(RejectsBootForExactShippingVariant)
    {
        using namespace dh::build;
        const auto host = dh::current_host_target();
        const auto qualify = dh::unreal_build_target_resolver({}, {}, host);
        dh::ResolvedPackageOptions options;
        options.scenes.push_back({"harbor", "/Game/Harbor", {}});
        options.boot = options.scenes.front();
        options.strict = true;
        const auto spec = resolve(BuildOperation::Package, {{}, BuildConfiguration::Shipping}, host);
        try
        {
            qualify(spec, options);
            Assert::Fail(L"Expected boot verification to reject Shipping");
        }
        catch (const std::invalid_argument &error)
        {
            Assert::IsTrue(std::string_view(error.what()).find("Shipping boot verification is unsupported") !=
                           std::string_view::npos);
        }
    }

    TEST_METHOD(RejectsSelectedClientAndServerBeforeDiscovery)
    {
        using namespace dh::build;
        constexpr auto host = dh::HostTarget::Windows;
        const auto qualify = dh::unreal_build_target_resolver({}, {}, host);
        dh::ResolvedPackageOptions options;
        options.scenes.push_back({"harbor", "/Game/Harbor", {}});
        options.strict = true;
        for (const auto role : {BuildRole::Client, BuildRole::Server})
        {
            const auto spec = resolve(BuildOperation::Package, {role, BuildConfiguration::Development}, host);
            try
            {
                qualify(spec, options);
                Assert::Fail(L"Expected selected packaging to require a Game target");
            }
            catch (const std::invalid_argument &error)
            {
                Assert::IsTrue(std::string_view(error.what()).find("require the Game role on Win64") !=
                               std::string_view::npos);
            }
        }
    }

    TEST_METHOD(RejectsSelectionBeforeUsingAnyEngineTools)
    {
        dh::engine::BoundOperation step{dh::Operation::Package};
        step.package.scenes.push_back({"harbor", "/Game/Harbor", {}});
        const dh::UnrealOperationPorts port;
        const auto host = dh::current_host_target();
        const auto lower = [&](const auto &probe) { return port.lower({probe, step, host, {}, {}}).status; };
        Assert::IsTrue(lower(port.probe({{}, host, true})) == dh::engine::Status::Unsupported);
        step.package.scenes.clear();
        step.package.strict = true;
        Assert::IsTrue(lower(port.probe({{}, host, true})) == dh::engine::Status::Unsupported);
    }
};
} // namespace tests
