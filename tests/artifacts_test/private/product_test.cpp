#include <CppUnitTest.h>
#include <artifacts/models/products.hpp>
#include <future>
#include <result/throwing_boundary.hpp>
#include <test_support/artifacts_test/archive_fixture.hpp>
#include <thread>
#include <type_traits>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
static_assert(!std::is_constructible_v<dh::EditorSourceStamp, dh::SourceSnapshot>);
static_assert(!std::is_constructible_v<dh::EditorSourceStamp, std::string>);
static_assert(!std::is_invocable_v<decltype(dh::editor_source_stamp), dh::SourceSnapshot>);

TEST_CLASS(ArtifactProductTests)
{
  public:
    TEST_METHOD(EditorSourceFormsCompareByValueAndOnlyFullEvidenceAuthorizesWork)
    {
        using namespace dh;
        const EditorSourceEvidence expected{44,
                                            41,
                                            "//Depot/Main",
                                            {SourceSnapshotState::Verified, 43, 41, "observed"},
                                            {"engine", 40, "import digest"},
                                            "inputs digest"};
        const ResolvedEditorBundle absent{"Editor", 1, "Game"};
        Assert::IsTrue(absent == ResolvedEditorBundle{"Editor", 1, "Game"});
        Assert::IsTrue(absent.full_source() == nullptr);
        const ResolvedEditorBundle summary{"Editor", 1, "Game", EditorSourceStamp::from_summary(44, 41)};
        Assert::IsTrue(summary.source == EditorSourceStamp::from_summary(44, 41));
        Assert::IsFalse(summary.source == EditorSourceStamp::from_summary(44, 40));
        Assert::IsTrue(summary.full_source() == nullptr);
        Assert::IsFalse(absent == summary);

        auto copied = [&] {
            auto captured = expected;
            const ResolvedEditorBundle original{"Editor", 1, "Game", editor_source_stamp(captured)};
            captured.branch = "//Depot/Other";
            return ResolvedEditorBundle{original};
        }();
        const auto retained = std::move(copied);
        Assert::IsTrue(retained.source == editor_source_stamp(expected));
        Assert::IsFalse(summary == retained);
        Assert::IsTrue(retained.source->stream_change() == summary.source->stream_change());
        Assert::IsTrue(retained.source->code_change() == summary.source->code_change());
        Assert::IsTrue(retained.full_source() && *retained.full_source() == expected);

        auto changed = expected;
        changed.project.change = 42;
        Assert::IsFalse(retained.source == editor_source_stamp(changed));
        changed = expected;
        changed.branch = "//Depot/Other";
        Assert::IsFalse(retained.source == editor_source_stamp(changed));
        changed = expected;
        changed.engine.attestation_sha256 = "other import digest";
        Assert::IsFalse(retained.source == editor_source_stamp(changed));
        changed = expected;
        changed.build_inputs_sha256 = "other inputs digest";
        Assert::IsFalse(retained.source == editor_source_stamp(changed));
    }

    TEST_METHOD(IdentifiesContentIndependentOfOriginAndRejectsInvalidProductRoles)
    {
        Fixture fixture;
        using dh::build::BuildRole;
        artifact::Manifest manifest{
            artifact::GamePackage{BuildRole::Game}, {}, fixture.product.manifest.files};
        const auto first = dh::legacy::value_or_throw(artifact::content_identity(manifest));
        constexpr std::string_view canonical =
            R"({"schema":1,"product":"game-package","role":"game","files":[{"path":"game/artifact.pak","bytes":3,"sha256":"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}]})";
        Assert::IsTrue(first.sha256 == dh::legacy::value_or_throw(artifact::sha256(canonical)));

        manifest.origin.project = "AnotherProject";
        manifest.origin.source_provider = artifact::SourceProvider::Git;
        manifest.origin.source_revision = "known-source-revision";
        Assert::IsTrue(dh::legacy::value_or_throw(
                           artifact::source_provider_name(*manifest.origin.source_provider)) == "git");
        Assert::IsTrue(first == dh::legacy::value_or_throw(artifact::content_identity(manifest)));
        ++manifest.files.begin()->second.bytes;
        Assert::IsTrue(first != dh::legacy::value_or_throw(artifact::content_identity(manifest)));
        --manifest.files.begin()->second.bytes;

        manifest.product = artifact::GamePackage{BuildRole::Client};
        Assert::IsTrue(first != dh::legacy::value_or_throw(artifact::content_identity(manifest)));
        manifest.product = artifact::GamePackage{BuildRole::Server};
        Assert::IsTrue(first != dh::legacy::value_or_throw(artifact::content_identity(manifest)));
        manifest.product = artifact::EditorBundle{};
        Assert::IsTrue(first != dh::legacy::value_or_throw(artifact::content_identity(manifest)));
        manifest.product = artifact::ToolBundle{};
        Assert::IsTrue(first != dh::legacy::value_or_throw(artifact::content_identity(manifest)));

        manifest.product = artifact::GamePackage{BuildRole::Editor};
        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::legacy::value_or_throw(artifact::content_identity(manifest)); });
    }

    TEST_METHOD(InterruptedCopyReturnsCheckpointErrorAndRemovesPartialFile)
    {
        Fixture fixture;
        const auto source = fixture.root / "source";
        const auto destination = fixture.root / "copy";
        const std::string bytes(2 * 1024 * 1024, 'x');
        write(source, bytes);
        unsigned checkpoints = 0;

        const auto interrupted = artifact::copy_verified_file(source, destination, [&] {
            if (++checkpoints == 2)
            {
                return dh::Result<void>::failure({dh::ErrorCode::Cancelled, "fixture stopped during copy"});
            }

            return dh::Result<void>::success();
        });
        Assert::IsTrue(interrupted.error_if() != nullptr);
        Assert::IsTrue(interrupted.error_if()->code == dh::ErrorCode::Cancelled);
        Assert::IsTrue(interrupted.error_if()->message == "fixture stopped during copy");
        Assert::IsTrue(checkpoints == 2);
        Assert::IsFalse(fs::exists(destination));
        Assert::IsTrue(fs::file_size(source) == bytes.size());

        const auto retried = artifact::copy_verified_file(source, destination, {});
        Assert::IsTrue(retried.value_if() != nullptr);
        Assert::IsTrue(retried.value_if()->bytes == bytes.size());
        const auto collision = artifact::copy_verified_file(source, destination, {});
        Assert::IsTrue(collision.error_if() != nullptr);
        Assert::IsTrue(collision.error_if()->code == dh::ErrorCode::IoFailure);
        Assert::IsTrue(fs::file_size(destination) == bytes.size());
    }

    TEST_METHOD(CancelledPublicationNeverCallsProvider)
    {
        Fixture fixture;
        const auto &manifest = fixture.product.manifest;
        const artifact::PublicationRequest request{"qa", manifest.product, manifest.origin.build.value()};
        const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        RecordingProvider provider;
        const auto cancelled = artifact::publish_verified(provider, request, product, {}, [] {
            return dh::Result<void>::failure({dh::ErrorCode::Cancelled, "Cancelled"});
        });
        Assert::IsTrue(cancelled.error_if() != nullptr);
        Assert::IsTrue(cancelled.error_if()->code == dh::ErrorCode::Cancelled);
        Assert::IsTrue(cancelled.error_if()->message == "Cancelled");
        Assert::AreEqual(size_t{0}, provider.calls);
    }

    TEST_METHOD(ProductSpecificVerificationPrecedesAnyProviderCall)
    {
        Fixture fixture;
        auto manifest = fixture.product.manifest;
        artifact::PublicationRequest request{"qa", manifest.product, manifest.origin.build.value()};
        RecordingProvider provider;
        const auto publish = [&] {
            const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
            return dh::legacy::value_or_throw(artifact::publish_verified(provider, request, product));
        };

        manifest.strict_game.reset();
        Assert::ExpectException<std::invalid_argument>([&] { publish(); });

        using dh::build::BuildRole;
        manifest.product = request.product = artifact::EditorBundle{};
        manifest.origin.build->role = request.planned_build.role = BuildRole::Editor;
        Assert::ExpectException<std::invalid_argument>([&] { publish(); });

        manifest.product = request.product = artifact::ToolBundle{};
        manifest.origin.build->role = request.planned_build.role = BuildRole::Program;
        Assert::ExpectException<std::invalid_argument>([&] { publish(); });

        manifest = fixture.product.manifest;
        request = {"qa", manifest.product, manifest.origin.build.value()};
        request.planned_build.target = "WrongBuild";
        Assert::ExpectException<std::runtime_error>([&] { publish(); });
        request.planned_build = manifest.origin.build.value();

        manifest.strict_game->boot_scene = "/Game/Maps/Unverified";
        Assert::ExpectException<std::invalid_argument>([&] { publish(); });
        manifest.strict_game = fixture.product.manifest.strict_game;
        manifest.origin.source_revision = "";
        Assert::ExpectException<std::invalid_argument>([&] { publish(); });
        manifest.origin.source_revision.reset();
        Assert::AreEqual(size_t{0}, provider.calls);

        request.logical_name = "harbor-preview";
        const auto first = publish();
        request.logical_name = "harbor-release";
        const auto second = publish();
        Assert::AreEqual(size_t{2}, provider.calls);
        Assert::IsTrue(provider.name == request.logical_name);
        Assert::IsTrue(first.content == second.content);

        manifest.logical_name = "wrong-name";
        Assert::ExpectException<std::invalid_argument>([&] { publish(); });
        request.logical_name = manifest.logical_name = "release";
        Assert::IsTrue(publish().content == first.content);
        request.logical_name = "../unsafe";
        Assert::ExpectException<std::invalid_argument>([&] { publish(); });
        Assert::AreEqual(size_t{3}, provider.calls);
    }

    TEST_METHOD(DefaultLogicalNamesDistinguishProductsAndPreserveExactTargets)
    {
        using dh::build::BuildRole;
        auto origin = test_manifest({}).origin;
        origin.project = "HarborGame.uproject";
        origin.build->target.reset();
        Assert::IsTrue(dh::legacy::value_or_throw(
                           artifact::default_logical_name(artifact::GamePackage{BuildRole::Game}, origin)) ==
                       "HarborGame-Win64-Development");
        origin.build->role = BuildRole::Client;
        Assert::IsTrue(dh::legacy::value_or_throw(artifact::default_logical_name(
                           artifact::GamePackage{BuildRole::Client}, origin)) ==
                       "HarborGameClient-Win64-Development");
        origin.build->role = BuildRole::Server;
        Assert::IsTrue(dh::legacy::value_or_throw(artifact::default_logical_name(
                           artifact::GamePackage{BuildRole::Server}, origin)) ==
                       "HarborGameServer-Win64-Development");
        origin.build->role = BuildRole::Editor;
        origin.project = "HarborGameEditor.uproject";
        Assert::IsTrue(dh::legacy::value_or_throw(artifact::default_logical_name(
                           artifact::EditorBundle{}, origin)) == "HarborGameEditor-Win64-Development");
        origin.project = "HarborGame.uproject";
        Assert::IsTrue(dh::legacy::value_or_throw(artifact::default_logical_name(
                           artifact::EditorBundle{}, origin)) == "HarborGameEditor-Win64-Development");
        origin.build->target = "StudioTools";
        Assert::IsTrue(dh::legacy::value_or_throw(artifact::default_logical_name(
                           artifact::EditorBundle{}, origin)) == "StudioTools-Win64-Development");
    }

    TEST_METHOD(UgsReuseRequiresVerifiedMatchingArchivesAndCodeInputs)
    {
        Fixture fixture;
        auto manifest = fixture.product.manifest;
        manifest.product = artifact::EditorBundle{};
        manifest.strict_game.reset();
        manifest.logical_name = "Editor";
        auto &origin = manifest.origin;
        origin.build->role = dh::build::BuildRole::Editor;
        origin.source_provider = artifact::SourceProvider::Perforce;
        origin.source_changelist = 3;
        origin.source_revision = "3";
        origin.engine_revision = "fixture";
        origin.engine_import_changelist = 6;
        origin.engine_import_sha256 = std::string(64, 'a');
        origin.engine_build_changelist = 6;
        origin.editor_code_changelist = 6;
        origin.stream_changelist = 6;
        origin.editor_stream_sha256 = std::string(64, 'b');
        origin.editor_inputs_sha256 = std::string(64, 'c');
        const auto build = [&] {
            return artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        };

        const auto first = build();
        const auto original = dh::legacy::value_or_throw(artifact::export_zip(first, fixture.root / "first"));
        const auto retained = dh::legacy::value_or_throw(
            artifact::verify_zip_export(original.path, manifest, original.archive));
        Assert::IsTrue(retained.content == original.content && retained.archive == original.archive);
        const artifact::FileEvidence wrong_digest{original.archive.bytes, std::string(64, '0')};
        Assert::ExpectException<std::runtime_error>([&] {
            dh::legacy::value_or_throw(artifact::verify_zip_export(original.path, manifest, wrong_digest));
        });
        const artifact::VerifiedEditorArchive previous{first, original};
        Assert::IsTrue(dh::legacy::value_or_throw(artifact::editor_archive_update(previous, {})) ==
                       artifact::EditorArchiveDecision::Publish);

        origin.source_changelist = 7;
        origin.source_revision = "7";
        origin.stream_changelist = 7;
        const auto content = build();
        const auto second =
            dh::legacy::value_or_throw(artifact::export_zip(content, fixture.root / "second"));
        Assert::IsTrue(original.path.filename() == second.path.filename());
        Assert::IsTrue(dh::legacy::value_or_throw(artifact::editor_archive_update(
                           {content, second}, previous)) == artifact::EditorArchiveDecision::Reuse);

        origin.editor_inputs_sha256 = std::string(64, 'd');
        const auto conflict = build();
        Assert::ExpectException<std::invalid_argument>([&] {
            dh::legacy::value_or_throw(artifact::editor_archive_update({conflict, second}, previous));
        });

        origin.source_revision = "8";
        origin.source_changelist = 8;
        origin.stream_changelist = 8;
        origin.engine_build_changelist = 8;
        origin.editor_code_changelist = 8;
        const auto code = build();
        const auto third = dh::legacy::value_or_throw(artifact::export_zip(code, fixture.root / "third"));
        Assert::IsTrue(dh::legacy::value_or_throw(artifact::editor_archive_update({code, third}, previous)) ==
                       artifact::EditorArchiveDecision::Publish);
        Assert::ExpectException<std::invalid_argument>([&] {
            dh::legacy::value_or_throw(
                artifact::editor_archive_update(previous, artifact::VerifiedEditorArchive{code, third}));
        });
        write(original.path, "corrupt");
        Assert::ExpectException<std::runtime_error>(
            [&] { dh::legacy::value_or_throw(artifact::editor_archive_update({code, third}, previous)); });
    }
};
} // namespace tests
