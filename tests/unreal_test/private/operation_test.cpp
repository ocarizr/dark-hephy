#include "adapter_internals.hpp"
#include "package_product.hpp"
#include <CppUnitTest.h>
#include <chrono>
#include <fstream>
#include <result/throwing_boundary.hpp>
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
            verify_package_source("Game.uproject", options, inspect_package);
        };
        source_reads = 0;
        verify({});
        Assert::AreEqual(0, source_reads);

        observed_package_source = {.git_revision = "git-fixture",
                                   .workspace = GitWorkspace{{}, Cleanliness::Dirty}};
        const auto git = package_source_naming(observed_package_source, true);
        Assert::IsTrue(git.source_revision == "git-fixture" && !git.project_snapshot &&
                       !git.source_changelist);
        verify({.source_revision = git.source_revision});
        Assert::AreEqual(1, source_reads);
        Assert::IsFalse(package_source_naming(observed_package_source, false).source_revision.has_value());
        observed_package_source.git_revision = "new-revision";
        Assert::ExpectException<std::runtime_error>(
            [&] { verify({.source_revision = git.source_revision}); });

        const SourceSnapshot verified{State::Verified, 81, 56, "observed"};
        observed_package_source = {.perforce = verified};
        const auto p4 = package_source_naming(observed_package_source, false);
        Assert::IsTrue(p4.source_revision == "81" && p4.source_changelist == 81 &&
                       p4.project_snapshot == verified && p4.source_diagnostic == "observed");
        const ResolvedPackageOptions strict{
            .strict = true, .source_revision = p4.source_revision, .project_snapshot = p4.project_snapshot};
        verify(strict);
        Assert::ExpectException<std::runtime_error>([&] { verify({.source_revision = p4.source_revision}); });
        observed_package_source = {.git_revision = p4.source_revision};
        Assert::ExpectException<std::runtime_error>([&] { verify(strict); });
        for (const auto &different : {SourceSnapshot{State::Modified, 81, 56, "observed"},
                                      SourceSnapshot{State::Verified, 82, 56, "observed"},
                                      SourceSnapshot{State::Verified, 81, 57, "observed"},
                                      SourceSnapshot{State::Verified, 81, 56, "new diagnostic"}})
        {
            observed_package_source = {.perforce = different};
            Assert::ExpectException<std::runtime_error>([&] { verify(strict); });
        }

        observed_package_source = {.perforce = SourceSnapshot{State::Unavailable, {}, {}, "fixture offline"}};
        const auto unavailable = package_source_naming(observed_package_source, true);
        Assert::IsTrue(!unavailable.source_revision && !unavailable.source_changelist &&
                       unavailable.project_snapshot == observed_package_source.perforce &&
                       unavailable.source_diagnostic == "fixture offline");
        verify({.project_snapshot = unavailable.project_snapshot});
        Assert::ExpectException<std::runtime_error>(
            [&] { verify({.strict = true, .project_snapshot = unavailable.project_snapshot}); });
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
        const auto &origin = perforce.manifest().origin;
        Assert::IsTrue(origin.source_provider == artifacts::SourceProvider::Perforce &&
                       origin.source_revision == "81" && origin.source_changelist == 81 &&
                       origin.source_code_changelist == 56);
        Assert::IsTrue(origin.build == identity && origin.engine_revision == "engine-revision" &&
                       origin.engine_import_changelist == 50 && origin.engine_import_sha256 == "pin" &&
                       origin.engine_build_changelist == 70);
        Assert::IsFalse(perforce.allows_legacy_directory_replay());
        options.project_snapshot->state = SourceSnapshotState::Inconsistent;
        Assert::ExpectException<std::runtime_error>([&] { strict_product(options, false, {}); });

        options.project_snapshot.reset();
        options.source_revision = "git-fixture";
        const auto git = strict_product(options, true, {});
        const auto &git_origin = git.manifest().origin;
        Assert::IsTrue(git_origin.source_provider == artifacts::SourceProvider::Git &&
                       git_origin.source_revision == "git-fixture" && !git_origin.source_changelist &&
                       !git_origin.source_code_changelist && !git_origin.engine_import_changelist);
        Assert::IsTrue(git.allows_legacy_directory_replay());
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
            unreal_detail::build_ugs_editor(
                source, project, editor, bundle, output, {},
                [] { Assert::Fail(L"Build started copying the source"); }, inspect);
        };
        Assert::ExpectException<std::runtime_error>([&] { build(nullptr); });
        bundle.source = EditorSourceStamp::from_summary(44, 41);
        Assert::ExpectException<std::runtime_error>([&] { build(nullptr); });
        bundle.source = editor_source_stamp({44,
                                             41,
                                             "//Depot/Main",
                                             {SourceSnapshotState::Verified, 43, 41},
                                             {"engine", 40, "pin"},
                                             "inputs"});
        Assert::ExpectException<std::runtime_error>([&] {
            build([](const auto &, const auto &) -> dh::Result<EditorSourceEvidence> {
                return dh::Result<EditorSourceEvidence>::success(
                    EditorSourceEvidence{44,
                                         41,
                                         "//Depot/Main",
                                         {SourceSnapshotState::Verified, 43, 41},
                                         {"engine", 40, "pin"},
                                         "different inputs"});
            });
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
            "Editor", 1, "Game", editor_source_stamp(dh::legacy::value_or_throw(inspect(project, source)))};
        Assert::ExpectException<std::runtime_error>([&] {
            unreal_detail::build_ugs_editor(source, project, editor, bundle, output, {}, [] {}, inspect);
        });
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
        const auto ordinary = adapter.lower(request);
        Assert::IsTrue(ordinary.status == Status::Ready);
        Assert::IsTrue(ordinary.work == adapter.lower(request).work);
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
        Assert::IsTrue(adapter.lower(request).status == Status::Unsupported);
        static constexpr dh::Capability selected[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage};
        probe.adapter.capabilities = selected;
        const auto strict = adapter.lower(request);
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
        const auto smoke = adapter.lower(request);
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
        const auto validation = adapter.lower(request);
        const auto &validation_command = std::get<Invocation>(validation.work.front());
        const std::vector<std::string> validation_arguments{
            "Harbor Game.uproject", "-run=DataValidation", "-unattended", "-nop4", "-NullRHI", "-stdout"};
        Assert::IsTrue(validation_command.arguments == validation_arguments);
        Assert::IsTrue(validation.expected == EvidenceKind::ToolCompletion);
        Assert::IsFalse(fs::exists(output));
    }
};
} // namespace tests
