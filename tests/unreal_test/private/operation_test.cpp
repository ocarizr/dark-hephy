#include "adapter_internals.hpp"
#include "build_evidence.hpp"
#include "package_product.hpp"
#include <CppUnitTest.h>
#include <chrono>
#include <fstream>
#include <platform_contracts/paths.hpp>
#include <test_support/result_test/assertions.hpp>
#include <unreal/adapter.hpp>
#include <unreal/editor_bundle.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
namespace
{
namespace fs = std::filesystem;
constexpr auto smoke_log =
    "[2026.12.10-20.52.41:471][158]LogAutomationCommandLine: Display: Running 2 Automation Tests\r\n";
constexpr auto smoke_report = R"({"succeeded":0,"succeededWithWarnings":1,"failed":0,"notRun":0,"inProcess":0,
    "tests":[{"fullTestPath":"Harbor.Channel","state":"Success","errors":0,"warnings":1},
             {"fullTestPath":"Harbor.MultiDevice","state":"Skipped","errors":0,"warnings":1}]})";

thread_local dh::UnrealProjectSource observed_package_source;
thread_local int source_reads;

dh::Result<dh::UnrealProjectSource> inspect_package(dh::source_control::ProjectQuery query)
{
    Assert::IsTrue(query.descriptor == "Game.uproject" &&
                   query.inspection == dh::source_control::ProjectInspection::Revision);
    ++source_reads;
    return dh::Result<dh::UnrealProjectSource>::success(observed_package_source);
}

struct SmokeFiles
{
    fs::path root =
        fs::temp_directory_path() /
        ("dh-smoke-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    SmokeFiles()
    {
        fs::create_directory(root);
        std::ofstream(root / "automation.log", std::ios::binary) << smoke_log;
    }

    ~SmokeFiles()
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }

    void write_report(std::string_view report) const
    {
        std::ofstream(root / "index.json", std::ios::binary) << report;
    }
};
} // namespace

TEST_CLASS(UnrealOperationTests)
{
  public:
    TEST_METHOD(PackageSourceRevalidationRejectsChangedObservationsAndKeepsOrdinaryPolicy)
    {
        using namespace dh;
        using source_control::Cleanliness;
        using source_control::State;
        const auto verify = [](const ResolvedPackageOptions &options) {
            return verify_package_source("Game.uproject", options, inspect_package);
        };
        source_reads = 0;
        dh::testing::expect_value(verify({}));
        Assert::AreEqual(0, source_reads);

        observed_package_source = {.git_revision = "git-fixture",
                                   .workspace = GitWorkspace{{}, Cleanliness::Dirty}};
        const auto git = package_source_naming(observed_package_source, true);
        Assert::IsTrue(git.source_revision == "git-fixture" && !git.project_snapshot &&
                       !git.source_changelist);
        dh::testing::expect_value(verify({.source_revision = git.source_revision}));
        Assert::AreEqual(1, source_reads);
        Assert::IsFalse(package_source_naming(observed_package_source, false).source_revision.has_value());
        observed_package_source.git_revision = "new-revision";
        dh::testing::expect_operation_failure(verify({.source_revision = git.source_revision}));

        const SourceSnapshot verified{State::Verified, 81, 56, "observed"};
        observed_package_source = {.perforce = verified};
        const auto p4 = package_source_naming(observed_package_source, false);
        Assert::IsTrue(p4.source_revision == "81" && p4.source_changelist == 81 &&
                       p4.project_snapshot == verified && p4.source_diagnostic == "observed");
        const ResolvedPackageOptions strict{
            .strict = true, .source_revision = p4.source_revision, .project_snapshot = p4.project_snapshot};
        dh::testing::expect_value(verify(strict));
        dh::testing::expect_operation_failure(verify({.source_revision = p4.source_revision}));
        observed_package_source = {.git_revision = p4.source_revision};
        dh::testing::expect_operation_failure(verify(strict));
        for (const auto &different : {SourceSnapshot{State::Modified, 81, 56, "observed"},
                                      SourceSnapshot{State::Verified, 82, 56, "observed"},
                                      SourceSnapshot{State::Verified, 81, 57, "observed"},
                                      SourceSnapshot{State::Verified, 81, 56, "new diagnostic"}})
        {
            observed_package_source = {.perforce = different};
            dh::testing::expect_operation_failure(verify(strict));
        }

        observed_package_source = {.perforce = SourceSnapshot{State::Unavailable, {}, {}, "fixture offline"}};
        const auto unavailable = package_source_naming(observed_package_source, true);
        Assert::IsTrue(!unavailable.source_revision && !unavailable.source_changelist &&
                       unavailable.project_snapshot == observed_package_source.perforce &&
                       unavailable.source_diagnostic == "fixture offline");
        dh::testing::expect_value(verify({.project_snapshot = unavailable.project_snapshot}));
        dh::testing::expect_operation_failure(
            verify({.strict = true, .project_snapshot = unavailable.project_snapshot}));
    }

    TEST_METHOD(RejectsTruncatedUtf16BuildManifestAsEvidenceFailure)
    {
        const SmokeFiles scratch;
        const auto manifest = scratch.root / "ubt-manifest.xml";
        auto output = std::ofstream(manifest, std::ios::binary);
        output.write("\xff\xfe\x00", 3);
        output.close();
        Assert::IsTrue(output.good());

        const auto spec = dh::build::resolve(dh::build::BuildOperation::Build, {}, dh::HostTarget::Windows);
        Assert::IsTrue(spec.value_if() != nullptr);
        const dh::ResolvedBuild build{*spec.value_if()};
        const auto result = dh::unreal_detail::collect_build_evidence(
            manifest, build, dh::HostTarget::Windows, scratch.root / "Game.uproject",
            scratch.root / "engine");
        Assert::IsTrue(result.error_if() && result.error_if()->code == dh::ErrorCode::DependencyFailure);
        Assert::IsTrue(result.error_if()->message == "Invalid UTF-16 Unreal build manifest");
        Assert::IsFalse(fs::exists(scratch.root / "target-receipt.json"));
    }

    TEST_METHOD(StrictProductCarriesPackageSourceAndEngineIdentity)
    {
        using namespace dh;
        const build::Identity identity{"unreal",
                                       build::BuildRole::Game,
                                       build::BuildConfiguration::Shipping,
                                       build::TargetPlatform::Windows,
                                       build::Architecture::X64,
                                       "Game",
                                       "engine-build"};
        const auto strict_product = [&](const ResolvedPackageOptions &options, bool legacy,
                                        std::optional<source_control::EngineImport> import) {
            return unreal_detail::StrictPackageVerification::product(
                "Game.uproject", "stage", identity, {}, options, "engine-revision", PackageContainer::Pak,
                legacy, {}, import, 70);
        };
        ResolvedPackageOptions options{.source_revision = "81",
                                       .project_snapshot =
                                           SourceSnapshot{SourceSnapshotState::Verified, 81, 56}};
        const auto perforce =
            strict_product(options, false, source_control::EngineImport{"engine-revision", 50, "pin"});
        Assert::IsTrue(perforce.value_if() != nullptr);
        const auto &origin = perforce.value_if()->manifest().origin;
        Assert::IsTrue(origin.source_provider == artifacts::SourceProvider::Perforce &&
                       origin.source_revision == "81" && origin.source_changelist == 81 &&
                       origin.source_code_changelist == 56);
        Assert::IsTrue(origin.build == identity && origin.engine_revision == "engine-revision" &&
                       origin.engine_import_changelist == 50 && origin.engine_import_sha256 == "pin" &&
                       origin.engine_build_changelist == 70);
        Assert::IsFalse(perforce.value_if()->allows_legacy_directory_replay());
        options.project_snapshot->state = SourceSnapshotState::Inconsistent;
        const auto invalid = strict_product(options, false, {});
        Assert::IsTrue(invalid.error_if() != nullptr);

        options.project_snapshot.reset();
        options.source_revision = "git-fixture";
        const auto git = strict_product(options, true, {});
        Assert::IsTrue(git.value_if() != nullptr);
        const auto &git_origin = git.value_if()->manifest().origin;
        Assert::IsTrue(git_origin.source_provider == artifacts::SourceProvider::Git &&
                       git_origin.source_revision == "git-fixture" && !git_origin.source_changelist &&
                       !git_origin.source_code_changelist && !git_origin.engine_import_changelist);
        Assert::IsTrue(git.value_if()->allows_legacy_directory_replay());
    }

    TEST_METHOD(EditorBuildRejectsAbsentSummaryAndStaleEvidenceBeforeMaterializing)
    {
        using namespace dh;
        const SmokeFiles scratch;
        const auto source = scratch.root / "source";
        fs::create_directory(source);
        const auto output = scratch.root / "producer";
        const auto project = source / "Game.uproject";
        const ResolvedBuild editor{{build::BuildOperation::Build, build::BuildRole::Editor,
                                    build::BuildConfiguration::Development, build::TargetPlatform::Windows},
                                   "GameEditor",
                                   41};
        ResolvedEditorBundle bundle{"Editor", 1, "Game"};
        const auto build = [&](source_control::InspectBoundEditor inspect) {
            bool copying_started = false;
            const auto checkpoint = [&] {
                copying_started = true;
                return dh::Result<void>::failure(
                    {ErrorCode::InvalidState, "Build started copying the source"});
            };
            const auto built = unreal_detail::build_ugs_editor(source, project, editor, bundle, output, {},
                                                               checkpoint, inspect);
            Assert::IsFalse(copying_started, L"Build started copying the source");
            Assert::IsTrue(built.error_if() && built.error_if()->code == ErrorCode::Unavailable);
        };
        build(nullptr);
        bundle.source = EditorSourceStamp::from_summary(44, 41);
        build(nullptr);
        bundle.source = editor_source_stamp({44,
                                             41,
                                             "//Depot/Main",
                                             {SourceSnapshotState::Verified, 43, 41},
                                             {"engine", 40, "pin"},
                                             "inputs"});
        build([](const auto &, const auto &) -> dh::Result<EditorSourceEvidence> {
            return dh::Result<EditorSourceEvidence>::success(
                EditorSourceEvidence{44,
                                     41,
                                     "//Depot/Main",
                                     {SourceSnapshotState::Verified, 43, 41},
                                     {"engine", 40, "pin"},
                                     "different inputs"});
        });
        Assert::IsFalse(fs::exists(output));
    }

    TEST_METHOD(EditorBuildReinspectsAfterCopyAndStopsBeforeExecutingBuildTools)
    {
        using namespace dh;
        const SmokeFiles scratch;
        const auto source = scratch.root / "source";
        fs::create_directory(source);
        const auto project = source / "Game.uproject";
        std::ofstream(project) << "{}";
        const auto output = scratch.root / "producer";
        const auto inspect = [](const fs::path &, const fs::path &root) -> dh::Result<EditorSourceEvidence> {
            const auto copied = fs::exists(root.parent_path() / "producer/source/Game.uproject");
            return dh::Result<EditorSourceEvidence>::success(
                EditorSourceEvidence{44,
                                     41,
                                     "//Depot/Main",
                                     {SourceSnapshotState::Verified, 43, 41},
                                     {"engine", 40, "pin"},
                                     copied ? "different inputs" : "inputs"});
        };
        const ResolvedBuild editor{{build::BuildOperation::Build, build::BuildRole::Editor,
                                    build::BuildConfiguration::Development, build::TargetPlatform::Windows},
                                   "GameEditor",
                                   41};
        const ResolvedEditorBundle bundle{
            "Editor", 1, "Game", editor_source_stamp(dh::testing::expect_value(inspect(project, source)))};
        const auto result = unreal_detail::build_ugs_editor(
            source, project, editor, bundle, output, {}, [] { return dh::Result<void>::success(); }, inspect);
        Assert::IsTrue(result.error_if() && result.error_if()->code == ErrorCode::Unavailable);
        Assert::IsTrue(result.error_if()->message ==
                       "UGS source changed while materializing the build directory");
        Assert::IsTrue(fs::is_regular_file(output / "source/Game.uproject"));
        Assert::IsFalse(fs::exists(output / "editor.xml"));
    }

    TEST_METHOD(CountsWarningSuccessAndExcludesSkippedTests)
    {
        using namespace dh::engine;
        const SmokeFiles files;
        files.write_report(std::string("\xef\xbb\xbf") + smoke_report);
        const auto completed = dh::unreal_detail::read_smoke_evidence(0, files.root);
        Assert::IsTrue(completed.diagnostic.empty());
        const auto result = collect_evidence(EvidenceKind::Smoke, completed);
        Assert::IsTrue(result.status == Status::Ready);
        const auto &smoke = std::get<SmokeEvidence>(result.product);
        Assert::IsTrue(smoke.count == 1 && smoke.outcome == SmokeOutcome::Passed);
        Assert::IsTrue(smoke.report == files.root / "index.json" &&
                       smoke.log == files.root / "automation.log");

        const auto failed = dh::unreal_detail::read_smoke_evidence(47, files.root);
        Assert::IsTrue(collect_evidence(EvidenceKind::Smoke, failed).status == Status::ExecutionFailed);
    }

    TEST_METHOD(RejectsContradictoryAndInvalidAutomationReports)
    {
        using namespace dh::engine;
        const SmokeFiles files;
        const auto expect_invalid = [&](std::string_view report) {
            files.write_report(report);
            const auto completed = dh::unreal_detail::read_smoke_evidence(0, files.root);
            Assert::IsTrue(collect_evidence(EvidenceKind::Smoke, completed).status ==
                           Status::EvidenceUnavailable);
            Assert::IsFalse(completed.diagnostic.empty());
        };

        expect_invalid("");
        expect_invalid(R"({"succeeded":1,"tests":[)");
        auto report = std::string(smoke_report);
        report.replace(report.find("Harbor.MultiDevice"), std::string_view("Harbor.MultiDevice").size(),
                       "Harbor.Channel");
        expect_invalid(report);
        report = smoke_report;
        report.replace(report.find("Success"), std::string_view("Success").size(), "Skipped");
        expect_invalid(report);
        report = smoke_report;
        report.replace(report.find("\"warnings\":1"), std::string_view("\"warnings\":1").size(),
                       "\"warnings\":0");
        expect_invalid(report);
    }

    TEST_METHOD(ProjectAndArchivePathsAreSingleArguments)
    {
        const auto result =
            dh::package_arguments("My Game/Game.uproject", "My Products", dh::HostTarget::Windows);
        Assert::IsTrue(result.value_if() != nullptr);
        const auto &args = *result.value_if();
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
            const dh::ResolvedBuild build{
                dh::testing::expect_value(resolve(BuildOperation::Build, {role, configuration}, host)),
                std::string(target)};
            const auto args = dh::unreal_detail::build_arguments(tools, build, host, "Game Dir/Game.uproject",
                                                                 "Output Dir/manifest.xml");
            Assert::IsTrue(args.value_if() != nullptr);
            Assert::IsTrue(
                *args.value_if() ==
                std::vector<std::string>{
                    dh::testing::expect_value(dh::platform::path_to_utf8(
                        tools.root / "Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll")),
                    target, platform, config, "-Project=Game Dir/Game.uproject", "-NoUBTMakefiles",
                    "-WaitMutex", "-Manifest=Output Dir/manifest.xml"});
        };
        check(BuildRole::Client, BuildConfiguration::Test, dh::HostTarget::Linux, "Breakwater", "Linux",
              "Test");
        check(BuildRole::Server, BuildConfiguration::Shipping, dh::HostTarget::MacOS, "Lighthouse", "Mac",
              "Shipping");
    }

    TEST_METHOD(LowersUnrealPackagingDeterministicallyWithoutWriting)
    {
        namespace fs = std::filesystem;
        using namespace dh::engine;
        const fs::path project = "fixtures/Harbor Game.uproject";
        const fs::path output = "app01-uncreated-package";
        const auto host = dh::HostTarget::Windows;
        const dh::UnrealOperationPorts adapter({{}, "dotnet", "AutomationTool.dll", "engine"});
        auto probe = adapter.probe({{}, host});
        BoundOperation bound{dh::Operation::Package};
        const LowerRequest request{probe, bound, host, project, output};
        const auto ordinary = dh::testing::expect_value(adapter.lower(request));
        Assert::IsTrue(ordinary.status == Status::Ready);
        Assert::IsTrue(ordinary.work == dh::testing::expect_value(adapter.lower(request)).work);
        const auto &invocation = std::get<Invocation>(ordinary.work.front());
        Assert::IsTrue(invocation.executable == "dotnet");
        const std::vector<std::string> arguments{"AutomationTool.dll",
                                                 "BuildCookRun",
                                                 "-project=fixtures/Harbor Game.uproject",
                                                 "-platform=Win64",
                                                 "-clientconfig=Development",
                                                 "-build",
                                                 "-cook",
                                                 "-stage",
                                                 "-pak",
                                                 "-package",
                                                 "-unattended",
                                                 "-nop4",
                                                 "-archive",
                                                 "-archivedirectory=app01-uncreated-package"};
        Assert::IsTrue(invocation.arguments == arguments);
        Assert::IsTrue(ordinary.writable.front() == output);

        bound.package.strict = true;
        Assert::IsTrue(dh::testing::expect_value(adapter.lower(request)).status == Status::Unsupported);
        static constexpr dh::Capability selected[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage};
        probe.adapter.capabilities = selected;
        const auto strict = dh::testing::expect_value(adapter.lower(request));
        Assert::IsTrue(strict.status == Status::Ready);
        Assert::IsTrue(std::get<Action>(strict.work.front()) == Action::PackageSelected);
        Assert::IsTrue(strict.expected == EvidenceKind::StrictPackage);
        Assert::IsFalse(fs::exists(output));
    }

    TEST_METHOD(LowersExactEditorCommandsWithoutWriting)
    {
        namespace fs = std::filesystem;
        using namespace dh::engine;
        const fs::path project = "Harbor Game.uproject";
        const fs::path output = "editor-test-output";
        const auto host = dh::HostTarget::Windows;
        const dh::UnrealOperationPorts adapter(
            {"UnrealEditor-Cmd.exe", "dotnet", "AutomationTool.dll", "engine"});
        const auto probe = adapter.probe({{}, host});
        BoundOperation bound{dh::Operation::Test};
        const LowerRequest request{probe, bound, host, project, output};
        const auto smoke = dh::testing::expect_value(adapter.lower(request));
        const auto &smoke_command = std::get<Invocation>(smoke.work.front());
        const std::vector<std::string> smoke_arguments{"Harbor Game.uproject",
                                                       "-ExecCmds=Automation RunFilter Smoke; Quit",
                                                       "-ReportExportPath=editor-test-output",
                                                       "-abslog=" + (output / "automation.log").string(),
                                                       "-unattended",
                                                       "-nop4",
                                                       "-NullRHI",
                                                       "-nosplash"};
        Assert::IsTrue(smoke_command.executable == "UnrealEditor-Cmd.exe");
        Assert::IsTrue(smoke_command.arguments == smoke_arguments);
        Assert::IsTrue(smoke.expected == EvidenceKind::Smoke);

        bound.operation = dh::Operation::Validate;
        const auto validation = dh::testing::expect_value(adapter.lower(request));
        const auto &validation_command = std::get<Invocation>(validation.work.front());
        const std::vector<std::string> validation_arguments{
            "Harbor Game.uproject", "-run=DataValidation", "-unattended", "-nop4", "-NullRHI", "-stdout"};
        Assert::IsTrue(validation_command.arguments == validation_arguments);
        Assert::IsTrue(validation.expected == EvidenceKind::ToolCompletion);
        Assert::IsFalse(fs::exists(output));
    }
};
} // namespace tests
