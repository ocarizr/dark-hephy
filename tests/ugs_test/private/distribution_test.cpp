#include <CppUnitTest.h>
#include <array>
#include <artifacts/publication_compatibility.hpp>
#include <chrono>
#include <fstream>
#include <test_support/result_test/assertions.hpp>
#include <ugs/distribution.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh::artifacts::testing
{
struct ProductFixture
{
    static VerifiedProduct verified(Manifest manifest, const std::filesystem::path &stage)
    {
        return VerifiedProduct(std::move(manifest), stage, false, {});
    }
};
} // namespace dh::artifacts::testing

namespace tests
{
namespace
{
using namespace dh;
using namespace dh::ugs;
namespace fs = std::filesystem;

void write(const fs::path &path, std::string_view bytes)
{
    std::ofstream file(path, std::ios::binary);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

void write_oversized_receipt(const fs::path &receipt)
{
    std::ofstream file(receipt, std::ios::binary);
    file.seekp(16 * 1024 * 1024);
    file.put('\n');
    file.close();
    Assert::IsTrue(file.good());
}

struct Scratch
{
    fs::path root =
        fs::canonical(fs::temp_directory_path()) /
        ("darkhephy-ugs-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    Scratch()
    {
        Assert::IsTrue(fs::create_directory(root));
    }

    ~Scratch()
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
};

dh::Result<source_control::UgsApplicationSource> materialize(source_control::UgsApplicationQuery query)
{
    const auto inputs = fs::exists(query.root / "changed") ? "changed" : "reviewed";
    const auto change = fs::exists(query.root / "newer") ? 42 : 41;
    return dh::Result<source_control::UgsApplicationSource>::success(source_control::UgsApplicationSource{
        change, "//Depot/Main", dh::testing::expect_value(artifacts::sha256(inputs)),
        dh::testing::expect_value(artifacts::sha256("fixture channel"))});
}

dh::Result<void> build(const fs::path &root, const fs::path &, const fs::path &output,
                       const std::string &version)
{
    if (fs::exists(root / "no-build"))
    {
        throw std::logic_error("Fixture engine must not run when reusing output");
    }

    const auto published = output / "published";
    fs::create_directory(published);
    for (const auto *file :
         {"UnrealGameSync.dll", "ugs.dll", "UnrealGameSync.deps.json", "UnrealGameSync.runtimeconfig.json",
          "ugs.deps.json", "ugs.runtimeconfig.json", "UnrealGameSyncShared.dll", "EpicGames.Perforce.dll",
          "System.Windows.Forms.dll", "coreclr.dll", "hostfxr.dll", "hostpolicy.dll", "Toolbox.json"})
    {
        write(published / file, version);
    }

    std::array<char, 70> executable{};
    executable[0] = 'M';
    executable[1] = 'Z';
    executable[60] = 64;
    executable[64] = 'P';
    executable[65] = 'E';
    executable[68] = 0x64;
    executable[69] = static_cast<char>(0x86);
    for (const auto *file : {"UnrealGameSync.exe", "ugs.exe"})
    {
        write(published / file, {executable.data(), executable.size()});
    }

    write(published / "UnrealGameSync.pdb", "symbol fixture");
    return dh::Result<void>::success();
}

source_control::EditorSource editor_observation(const fs::path &, const fs::path &root)
{
    const auto change = fs::exists(root / "code-changed") ? 44 : 41;
    return {43,
            change,
            "//Depot/Main",
            {source_control::State::Verified, 43, change},
            {"fixture-import", 40, dh::testing::expect_value(artifacts::sha256("engine"))},
            dh::testing::expect_value(
                artifacts::sha256(fs::exists(root / "inputs-changed") ? "changed inputs" : "editor inputs"))};
}

dh::Result<source_control::EditorSource> inspect_editor(const fs::path &project, const fs::path &root)
{
    return dh::Result<source_control::EditorSource>::success(editor_observation(project, root));
}

dh::Result<build::Identity> editor_identity(const ResolvedBuild &variant, std::int64_t code_change)
{
    auto identity = dh::testing::expect_value(variant.identity("fixture"));
    identity.engine_build = "engine-" + std::to_string(code_change);
    return dh::Result<build::Identity>::success(std::move(identity));
}

dh::Result<bool> editor_payload(const fs::path &, const fs::path &)
{
    return dh::Result<bool>::success(true);
}

artifacts::VerifiedProduct editor_stage(const fs::path &stage, const fs::path &relative,
                                        const ResolvedBuild &build, const ResolvedEditorBundle &bundle,
                                        const Checkpoint &checkpoint)
{
    artifacts::FileInventory files;
    for (const auto *name : {"Engine/Build/Build.version", "Engine/Build/PrecompiledBinaries.txt",
                             "Game/Intermediate/TargetInfo.json", "Game/Binaries/Win64/Game.dll"})
    {
        const auto path = stage / name;
        fs::create_directories(path.parent_path());
        write(path, name);
        files.emplace(name, dh::testing::expect_value(artifacts::measure(path, checkpoint)));
    }

    const auto *observed = bundle.full_source();
    Assert::IsNotNull(observed);
    const auto &source = *observed;
    auto origin = dh::testing::expect_value(artifacts::editor_origin(
        relative, dh::testing::expect_value(editor_identity(build, source.code_change)), source,
        std::to_string(42), 42, source.code_change, 42));
    return artifacts::testing::ProductFixture::verified(
        {artifacts::EditorBundle{}, std::move(origin), std::move(files), {}, bundle.name}, stage);
}

ResumeReceipt configured_resume(const fs::path &path, std::string pin)
{
    const auto utf8 = path.u8string();
    auto selected = dh::testing::expect_value(
        select_resume_receipt(std::string(utf8.begin(), utf8.end()), std::move(pin)));
    Assert::IsTrue(selected.has_value());
    return std::move(*selected);
}

struct ApplicationFixture
{
    Scratch scratch;
    fs::path source = scratch.root / "source";
    fs::path producer = scratch.root / "producer";
    fs::path run = scratch.root / "run";
    fs::path receipt = producer / "ugs-update.json";
    ApplicationPorts ports{{"0123456789012345678901234567890123456789"}, materialize, build};
    Checkpoint checkpoint = [] { return dh::Result<void>::success(); };

    ApplicationFixture()
    {
        fs::create_directory(source);
        fs::create_directory(run);
    }

    Archive produce() const
    {
        return dh::testing::expect_value(
            build_application(source, artifacts::UgsChannel::Preview, producer, checkpoint, ports));
    }

    dh::Result<Archive> resume(artifacts::UgsChannel channel, std::string_view pin,
                               std::string_view output) const
    {
        const auto resume = configured_resume(receipt, std::string(pin));
        return resume_application(source, channel, run / output, dh::testing::expect_value(resume.path()),
                                  resume.pin, checkpoint, ports);
    }
};
} // namespace

TEST_CLASS(UgsDistribution)
{
  public:
    TEST_METHOD(ResumeReceiptRequiresTheCompletePair)
    {
        const auto none = dh::testing::expect_value(select_resume_receipt({}, {}));
        Assert::IsFalse(none.has_value());

        constexpr auto pair_required = "Set both the UGS resume receipt and its independent SHA-256 pin";
        dh::testing::expect_failure(select_resume_receipt("retained.json", {}), pair_required);
        dh::testing::expect_failure(select_resume_receipt({}, "operator pin"), pair_required);
        dh::testing::expect_failure(select_resume_receipt(std::string(1, static_cast<char>(0xff)), {}),
                                    pair_required);

        const auto empty = dh::testing::expect_value(select_resume_receipt("", ""));
        Assert::IsTrue(empty.has_value());
        Assert::IsTrue(dh::testing::expect_value(empty->path()).empty());
        Assert::IsTrue(empty->pin.empty());
    }

    TEST_METHOD(ResumeReceiptDecodesItsPathAndPreservesThePin)
    {
        const fs::path path(u8"retained/\u00e9diteur.json");
        const auto selected = configured_resume(path, "operator pin");
        Assert::IsTrue(dh::testing::expect_value(selected.path()) == path);
        Assert::IsTrue(selected.pin == "operator pin");

        const auto malformed = dh::testing::expect_value(
            select_resume_receipt(std::string(1, static_cast<char>(0xff)), "operator pin"));
        Assert::IsTrue(malformed.has_value());
        dh::testing::expect_failure(malformed->path(), ErrorCode::IoFailure, "Cannot decode UTF-8 path");
    }

    TEST_METHOD(ApplicationReplaysPreviewAndPromotesIdenticalBytesWithoutBuilding)
    {
        ApplicationFixture fixture;
        const auto preview = fixture.produce();
        Assert::IsTrue(preview.zip.path.filename() == "UnstableRelease.zip");
        Assert::IsFalse(fs::exists(fixture.producer / "payload/UnrealGameSync.pdb"));
        write(fixture.source / "no-build", "");
        write(fixture.source / "newer", "");
        const auto pin =
            dh::testing::expect_value(artifacts::measure(fixture.receipt, fixture.checkpoint)).sha256;
        const auto replay =
            dh::testing::expect_value(fixture.resume(artifacts::UgsChannel::Preview, pin, "replay"));
        const auto live =
            dh::testing::expect_value(fixture.resume(artifacts::UgsChannel::Live, pin, "promotion"));
        Assert::IsTrue(preview.zip.path == replay.zip.path);
        Assert::IsTrue(preview.version == replay.version);
        Assert::IsTrue(live.zip.path.filename() == "Release.zip");
        Assert::IsTrue(preview.zip.archive == live.zip.archive);
        Assert::IsTrue(preview.version.channel_sha256 != live.version.channel_sha256);
        Assert::IsTrue(live.version.code_change == 41);
        Assert::IsTrue(fs::exists(fixture.run / "promotion/retained-ugs-update.json"));
    }

    TEST_METHOD(ApplicationRejectsBadPinChangedInputsAndTamperedPayload)
    {
        ApplicationFixture fixture;
        fixture.produce();
        const auto pin =
            dh::testing::expect_value(artifacts::measure(fixture.receipt, fixture.checkpoint)).sha256;
        dh::testing::expect_failure(
            fixture.resume(artifacts::UgsChannel::Preview, std::string(64, '0'), "bad-pin"));
        write(fixture.source / "changed", "");
        dh::testing::expect_failure(fixture.resume(artifacts::UgsChannel::Live, pin, "changed"));
        fs::remove(fixture.source / "changed");
        write(fixture.producer / "payload/Toolbox.json", "changed payload");
        dh::testing::expect_operation_failure(fixture.resume(artifacts::UgsChannel::Live, pin, "tampered"));
        Assert::IsTrue(fs::is_empty(fixture.run));
    }

    TEST_METHOD(ApplicationRejectsOversizedAndUnreadableReceiptsBeforeReuse)
    {
        ApplicationFixture fixture;
        fixture.produce();
        write(fixture.source / "no-build", "");
        write_oversized_receipt(fixture.receipt);
        dh::testing::expect_failure(fixture.resume(artifacts::UgsChannel::Preview, "", "too-large"),
                                    "UGS resume receipt exceeds the read limit");

        const auto unreadable = fixture.producer / "receipt-directory";
        fs::create_directory(unreadable);
        dh::testing::expect_failure(resume_application(fixture.source, artifacts::UgsChannel::Preview,
                                                       fixture.run / "unreadable", unreadable, "",
                                                       fixture.checkpoint, fixture.ports),
                                    ErrorCode::IoFailure, "Cannot read stable UGS resume receipt");
        Assert::IsTrue(fs::is_empty(fixture.run));
    }

    TEST_METHOD(EditorReusesContentOnlyHistoryAndRejectsChangedCodeAndWorkspaceCollisions)
    {
        Scratch scratch;
        const auto source = scratch.root / "source";
        const fs::path relative = "Game/Game.uproject";
        const auto project = source / relative;
        fs::create_directories(project.parent_path());
        write(project, "{}");
        const auto producer = scratch.root / "producer";
        fs::create_directory(producer);
        const auto run = scratch.root / "run";
        fs::create_directory(run);
        const ResolvedBuild build{{build::BuildOperation::Build, build::BuildRole::Editor,
                                   build::BuildConfiguration::Development, build::TargetPlatform::Windows},
                                  "GameEditor",
                                  41};
        const ResolvedEditorBundle bundle{"Editor", 1, "Game",
                                          editor_source_stamp(editor_observation(project, source))};
        const Checkpoint checkpoint = [] { return dh::Result<void>::success(); };
        const auto staged = editor_stage(producer / "stage", relative, build, bundle, checkpoint);
        const auto original = dh::testing::expect_value(
            export_editor(source, project, bundle, producer, staged, true, checkpoint, inspect_editor));
        const auto receipt = producer / "editor-bundle.json";
        const auto pin = dh::testing::expect_value(artifacts::measure(receipt, checkpoint)).sha256;
        const EditorPorts ports{inspect_editor, editor_payload, editor_identity, nullptr};
        const auto resume = configured_resume(receipt, pin);
        const auto resumed = dh::testing::expect_value(
            resume_editor(source, project, build, bundle, run / "reuse",
                          dh::testing::expect_value(resume.path()), resume.pin, checkpoint, ports));
        Assert::IsTrue(resumed.zip.path == original.archive.path);
        Assert::IsTrue(resumed.version == *original.version);
        Assert::IsTrue(resumed.version.code_change == 41 && resumed.version.project_change == 42);
        Assert::IsTrue(fs::exists(run / "reuse/archive-reuse.json"));
        const auto relative_resume = configured_resume("relative.json", pin);
        dh::testing::expect_failure(resume_editor(source, project, build, bundle, run / "relative",
                                                  dh::testing::expect_value(relative_resume.path()),
                                                  relative_resume.pin, checkpoint, ports),
                                    "UGS resume requires a bounded receipt outside the source and run roots");
        Assert::IsFalse(fs::exists(run / "relative"));

        const auto change_during_resume = [&] {
            write(source / "inputs-changed", "");
            return dh::Result<void>::success();
        };
        dh::testing::expect_failure(resume_editor(source, project, build, bundle, run / "late-change",
                                                  receipt, pin, change_during_resume, ports));
        Assert::IsFalse(fs::exists(run / "late-change"));
        fs::remove(source / "inputs-changed");

        const auto collision = source / "Game/Binaries/Win64/Game.dll";
        fs::create_directories(collision.parent_path());
        write(collision, "synced file");
        dh::testing::expect_failure(resume_editor(source, project, build, bundle, run / "collision", receipt,
                                                  pin, checkpoint, ports));
        Assert::IsFalse(fs::exists(run / "collision"));
        write(source / "code-changed", "");
        dh::testing::expect_operation_failure(
            resume_editor(source, project, build, bundle, run / "changed", receipt, pin, checkpoint, ports));
        Assert::IsFalse(fs::exists(run / "changed"));
        fs::remove(source / "code-changed");
        fs::remove(collision);
        std::ofstream(receipt, std::ios::app) << ' ';
        dh::testing::expect_failure(resume_editor(source, project, build, bundle, run / "tampered-receipt",
                                                  receipt, pin, checkpoint, ports));
        Assert::IsFalse(fs::exists(run / "tampered-receipt"));
        std::ofstream(original.archive.path, std::ios::binary | std::ios::app) << 'x';
        const auto new_pin = dh::testing::expect_value(artifacts::measure(receipt)).sha256;
        dh::testing::expect_operation_failure(resume_editor(
            source, project, build, bundle, run / "tampered-zip", receipt, new_pin, checkpoint, ports));
        Assert::IsFalse(fs::exists(run / "tampered-zip"));

        write_oversized_receipt(receipt);
        dh::testing::expect_failure(
            resume_editor(source, project, build, bundle, run / "too-large", receipt, pin, checkpoint, ports),
            "UGS resume receipt exceeds the read limit");
        Assert::IsFalse(fs::exists(run / "too-large"));
    }

    TEST_METHOD(EditorResumeAndExportRequireFullFreshSourceBeforeWriting)
    {
        Scratch scratch;
        const auto source = scratch.root / "source";
        const fs::path relative = "Game/Game.uproject";
        const auto project = source / relative;
        fs::create_directories(project.parent_path());
        write(project, "{}");
        const auto output = scratch.root / "output";
        fs::create_directory(output);
        const ResolvedBuild build{{build::BuildOperation::Build, build::BuildRole::Editor,
                                   build::BuildConfiguration::Development, build::TargetPlatform::Windows},
                                  "GameEditor",
                                  41};
        const auto observed = editor_observation(project, source);
        ResolvedEditorBundle bundle{"Editor", 1, "Game", editor_source_stamp(observed)};
        const Checkpoint checkpoint = [] { return dh::Result<void>::success(); };
        const auto staged = editor_stage(scratch.root / "stage", relative, build, bundle, checkpoint);
        const EditorPorts ports{inspect_editor, editor_payload, editor_identity, nullptr};
        const auto resume = [&] {
            return resume_editor(source, project, build, bundle, output / "replay", {}, {}, checkpoint,
                                 ports);
        };
        const auto export_bundle = [&] {
            return export_editor(source, project, bundle, output, staged, true, checkpoint, inspect_editor);
        };

        bundle.source.reset();
        dh::testing::expect_operation_failure(resume());
        dh::testing::expect_operation_failure(export_bundle());
        bundle.source = EditorSourceStamp::from_summary(observed.stream_change, observed.code_change);
        dh::testing::expect_operation_failure(resume());
        dh::testing::expect_operation_failure(export_bundle());
        bundle.source = editor_source_stamp(observed);
        write(source / "inputs-changed", "");
        dh::testing::expect_operation_failure(resume());
        dh::testing::expect_operation_failure(export_bundle());
        fs::remove(source / "inputs-changed");
        auto mismatched_build = build;
        mismatched_build.editor_code_changelist = 40;
        dh::testing::expect_operation_failure(resume_editor(source, project, mismatched_build, bundle,
                                                            output / "replay", {}, {}, checkpoint, ports));
        Assert::IsTrue(fs::is_empty(output));
    }

    TEST_METHOD(PublisherFailureCannotCommitALocalReceipt)
    {
        ApplicationFixture fixture;
        const auto archive = fixture.produce();
        static thread_local bool publisher_called = false;
        publisher_called = false;
        const auto stopped = [](std::string_view, const artifacts::ZipExport &,
                                const artifacts::ArchiveVersion &, const fs::path &, const Checkpoint &) {
            publisher_called = true;
            return dh::Result<std::string>::failure(
                {dh::ErrorCode::InvalidState, "Cancelled publisher continued"});
        };
        const auto cancelled = dh::ugs::publish_archive(
            "//Depot/Editor.zip", archive.zip, archive.version, fixture.run,
            [] { return dh::Result<void>::failure({dh::ErrorCode::Cancelled, "Cancelled"}); }, stopped);
        Assert::IsFalse(publisher_called, L"Cancelled publisher continued");
        Assert::IsTrue(cancelled.error_if() != nullptr);
        Assert::IsTrue(cancelled.error_if()->code == dh::ErrorCode::Cancelled);
        Assert::IsTrue(cancelled.error_if()->message == "Cancelled");
        const auto rejected = dh::ugs::publish_archive(
            "//Depot/Editor.zip", archive.zip, archive.version, fixture.run, {},
            [](std::string_view, const artifacts::ZipExport &, const artifacts::ArchiveVersion &,
               const fs::path &, const Checkpoint &) {
                return dh::Result<std::string>::failure(
                    {dh::ErrorCode::DependencyFailure, "fixture rejected"});
            });
        Assert::IsTrue(rejected.error_if() != nullptr);
        Assert::IsTrue(rejected.error_if()->message == "fixture rejected");
        Assert::IsTrue(fs::is_empty(fixture.run));
    }

    TEST_METHOD(PublisherCancellationDoesNotWriteALocalReceipt)
    {
        ApplicationFixture fixture;
        const auto archive = fixture.produce();
        const auto cancelled = dh::ugs::publish_archive(
            "//Depot/Editor.zip", archive.zip, archive.version, fixture.run,
            [] { return dh::Result<void>::success(); },
            [](std::string_view, const artifacts::ZipExport &, const artifacts::ArchiveVersion &,
               const fs::path &, const Checkpoint &) {
                return dh::Result<std::string>::failure({dh::ErrorCode::Cancelled, "Run cancelled"});
            });
        Assert::IsTrue(cancelled.error_if() && cancelled.error_if()->code == dh::ErrorCode::Cancelled);
        Assert::IsTrue(cancelled.error_if()->message == "Run cancelled");
        Assert::IsTrue(fs::is_empty(fixture.run));
    }

    TEST_METHOD(PublicationRejectsDowngradeWrongChannelAndSameVersionInputConflicts)
    {
        using artifacts::ArchiveVersion;
        using artifacts::EditorArchiveDecision;
        const ArchiveVersion head{42, {}, "preview", "reviewed"};
        Assert::IsTrue(dh::testing::expect_value(artifacts::archive_update(head, head)) ==
                       EditorArchiveDecision::Reuse);
        Assert::IsTrue(dh::testing::expect_value(artifacts::archive_update(
                           {43, {}, "preview", "reviewed"}, head)) == EditorArchiveDecision::Reuse);
        Assert::IsTrue(dh::testing::expect_value(artifacts::archive_update(
                           {44, {}, "preview", "restored"}, head)) == EditorArchiveDecision::Publish);
        dh::testing::expect_failure(artifacts::archive_update({41, {}, "preview", "reviewed"}, head));
        dh::testing::expect_failure(artifacts::archive_update({43, {}, "live", "reviewed"}, head));
        dh::testing::expect_failure(artifacts::archive_update({42, {}, "preview", "changed"}, head));
    }
};
} // namespace tests
