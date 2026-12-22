#include <CppUnitTest.h>
#include <future>
#include <test_support/artifacts_test/artifact_fixture.hpp>
#include <thread>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
TEST_CLASS(ArtifactProductTests)
{
  public:
    TEST_METHOD(IdentifiesContentIndependentOfOriginAndRejectsInvalidProductRoles)
    {
        Fixture fixture;
        using dh::build::BuildRole;
        artifact::Manifest manifest{
            artifact::GamePackage{BuildRole::Game}, {}, fixture.product.manifest.files};
        const auto first = artifact::content_identity(manifest);
        constexpr std::string_view canonical =
            R"({"schema":1,"product":"game-package","role":"game","files":[{"path":"game/artifact.pak","bytes":3,"sha256":"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}]})";
        Assert::IsTrue(first.sha256 == artifact::sha256(canonical));

        manifest.origin.project = "AnotherProject";
        manifest.origin.source_provider = artifact::SourceProvider::Git;
        manifest.origin.source_revision = "known-source-revision";
        Assert::IsTrue(artifact::source_provider_name(*manifest.origin.source_provider) == "git");
        Assert::IsTrue(first == artifact::content_identity(manifest));
        ++manifest.files.begin()->second.bytes;
        Assert::IsTrue(first != artifact::content_identity(manifest));
        --manifest.files.begin()->second.bytes;

        manifest.product = artifact::GamePackage{BuildRole::Client};
        Assert::IsTrue(first != artifact::content_identity(manifest));
        manifest.product = artifact::GamePackage{BuildRole::Server};
        Assert::IsTrue(first != artifact::content_identity(manifest));
        manifest.product = artifact::EditorBundle{};
        Assert::IsTrue(first != artifact::content_identity(manifest));
        manifest.product = artifact::ToolBundle{};
        Assert::IsTrue(first != artifact::content_identity(manifest));

        manifest.product = artifact::GamePackage{BuildRole::Editor};
        Assert::ExpectException<std::invalid_argument>([&] { artifact::content_identity(manifest); });
    }

    TEST_METHOD(CancelledPublicationNeverCallsProvider)
    {
        Fixture fixture;
        const auto &manifest = fixture.product.manifest;
        const artifact::PublicationRequest request{"qa", manifest.product, manifest.origin.build.value()};
        const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        RecordingProvider provider;
        Assert::ExpectException<std::runtime_error>([&] {
            artifact::publish_verified(provider, request, product, {},
                                       [] { throw std::runtime_error("Cancelled"); });
        });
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
            return artifact::publish_verified(provider, request, product);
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
        Assert::IsTrue(artifact::default_logical_name(artifact::GamePackage{BuildRole::Game}, origin) ==
                       "HarborGame-Win64-Development");
        origin.build->role = BuildRole::Client;
        Assert::IsTrue(artifact::default_logical_name(artifact::GamePackage{BuildRole::Client}, origin) ==
                       "HarborGameClient-Win64-Development");
        origin.build->role = BuildRole::Server;
        Assert::IsTrue(artifact::default_logical_name(artifact::GamePackage{BuildRole::Server}, origin) ==
                       "HarborGameServer-Win64-Development");
        origin.build->role = BuildRole::Editor;
        origin.project = "HarborGameEditor.uproject";
        Assert::IsTrue(artifact::default_logical_name(artifact::EditorBundle{}, origin) ==
                       "HarborGameEditor-Win64-Development");
        origin.project = "HarborGame.uproject";
        Assert::IsTrue(artifact::default_logical_name(artifact::EditorBundle{}, origin) ==
                       "HarborGameEditor-Win64-Development");
        origin.build->target = "StudioTools";
        Assert::IsTrue(artifact::default_logical_name(artifact::EditorBundle{}, origin) ==
                       "StudioTools-Win64-Development");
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
        const auto original = artifact::export_zip(first, fixture.root / "first");
        const auto retained = artifact::verify_zip_export(original.path, manifest, original.archive);
        Assert::IsTrue(retained.content == original.content && retained.archive == original.archive);
        const artifact::FileEvidence wrong_digest{original.archive.bytes, std::string(64, '0')};
        Assert::ExpectException<std::runtime_error>(
            [&] { artifact::verify_zip_export(original.path, manifest, wrong_digest); });
        const artifact::VerifiedEditorArchive previous{first, original};
        Assert::IsTrue(artifact::editor_archive_update(previous, {}) ==
                       artifact::EditorArchiveDecision::Publish);

        origin.source_changelist = 7;
        origin.source_revision = "7";
        origin.stream_changelist = 7;
        const auto content = build();
        const auto second = artifact::export_zip(content, fixture.root / "second");
        Assert::IsTrue(original.path.filename() == second.path.filename());
        Assert::IsTrue(artifact::editor_archive_update({content, second}, previous) ==
                       artifact::EditorArchiveDecision::Reuse);

        origin.editor_inputs_sha256 = std::string(64, 'd');
        const auto conflict = build();
        Assert::ExpectException<std::invalid_argument>(
            [&] { artifact::editor_archive_update({conflict, second}, previous); });

        origin.source_revision = "8";
        origin.source_changelist = 8;
        origin.stream_changelist = 8;
        origin.engine_build_changelist = 8;
        origin.editor_code_changelist = 8;
        const auto code = build();
        const auto third = artifact::export_zip(code, fixture.root / "third");
        Assert::IsTrue(artifact::editor_archive_update({code, third}, previous) ==
                       artifact::EditorArchiveDecision::Publish);
        Assert::ExpectException<std::invalid_argument>(
            [&] { artifact::editor_archive_update(previous, artifact::VerifiedEditorArchive{code, third}); });
        write(original.path, "corrupt");
        Assert::ExpectException<std::runtime_error>(
            [&] { artifact::editor_archive_update({code, third}, previous); });
    }
};
} // namespace tests
