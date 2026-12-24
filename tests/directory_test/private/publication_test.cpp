#include "publication_fixture.hpp"
#include <CppUnitTest.h>
#include <future>
#include <result/throwing_boundary.hpp>
#include <thread>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
TEST_CLASS(ArtifactDirectoryTests)
{
  public:
    TEST_METHOD(PerforceReceiptKeepsProjectCodeAndEngineChangesDistinct)
    {
        Fixture fixture;
        auto &origin = fixture.product.manifest.origin;
        origin.source_provider = artifact::SourceProvider::Perforce;
        origin.source_revision = "14";
        origin.source_changelist = 14;
        origin.source_code_changelist = 11;
        origin.engine_revision = "fixture-epic-revision";
        origin.engine_build_changelist = 0;
        origin.engine_import_changelist = 8;
        origin.engine_import_sha256 = std::string(64, 'a');
        const auto receipt = publish_directory(fixture.store, "qa", fixture.product);
        std::ifstream file(dh::from_utf8(receipt.location.reference), std::ios::binary);
        const std::string contents{std::istreambuf_iterator<char>(file), {}};
        Assert::IsTrue(contents.find(R"("source_provider":"perforce")") != std::string::npos);
        Assert::IsTrue(contents.find(R"("source_changelist":14)") != std::string::npos);
        Assert::IsTrue(contents.find(R"("source_code_changelist":11)") != std::string::npos);
        Assert::IsTrue(contents.find(R"("engine_build_changelist":0)") != std::string::npos);
        Assert::IsTrue(contents.find(R"("engine_import_changelist":8)") != std::string::npos);
        origin.source_code_changelist = 15;
        Assert::ExpectException<std::invalid_argument>(
            [&] { publish_directory(fixture.store, "qa", fixture.product); });
    }

    TEST_METHOD(PolicyEvidenceDistinguishesEqualBytesAndCannotBeReusedWithAnotherPolicy)
    {
        Fixture fixture;
        auto manifest = fixture.product.manifest;
        manifest.strict_game->content_policy =
            artifact::ContentQualification{dh::legacy::value_or_throw(artifact::sha256("QA")), 2, 1};
        const auto qa_report = fixture.root / "qa.json";
        write(qa_report, "QA");
        const auto qa =
            artifact::testing::ProductFixture::verified(manifest, fixture.stage, false, qa_report);
        const auto zip = dh::legacy::value_or_throw(artifact::export_zip(qa, fixture.root / "qa"));
        const artifact::PublicationRequest request{
            "qa",
            manifest.product,
            *manifest.origin.build,
            {},
            artifact::ArchivePublication{artifact::DirectoryTransfer::Copy, true}};
        artifact::DirectoryProvider provider(fixture.store, &zip);
        const auto first = dh::legacy::value_or_throw(artifact::publish_verified(provider, request, qa));
        Assert::IsTrue(
            dh::legacy::value_or_throw(artifact::publish_verified(provider, request, qa)).location.key ==
            first.location.key);
        const auto latest = fixture.store / "latest.json";
        const auto qa_latest = dh::legacy::value_or_throw(artifact::measure(latest));
        const auto receipt = drop_directory(first) / "receipt.json";
        std::ifstream input(receipt);
        const std::string json((std::istreambuf_iterator<char>(input)), {});
        Assert::IsTrue(json.find(artifact::content_qualification_json(*zip.content_policy)) !=
                       std::string::npos);

        manifest.strict_game->content_policy =
            artifact::ContentQualification{dh::legacy::value_or_throw(artifact::sha256("release")), 0, 0};
        const auto release_report = fixture.root / "release.json";
        write(release_report, "release");
        const auto release =
            artifact::testing::ProductFixture::verified(manifest, fixture.stage, false, release_report);
        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::legacy::value_or_throw(artifact::publish_verified(provider, request, release)); });
        Assert::IsTrue(dh::legacy::value_or_throw(artifact::measure(latest)) == qa_latest);
        const auto release_zip =
            dh::legacy::value_or_throw(artifact::export_zip(release, fixture.root / "release"));
        Assert::IsTrue(zip.content == release_zip.content && zip.archive == release_zip.archive);
        artifact::DirectoryProvider release_provider(fixture.store, &release_zip);
        Assert::IsTrue(
            dh::legacy::value_or_throw(artifact::publish_verified(release_provider, request, release))
                .location.key != first.location.key);

        fixture.product.manifest = qa.manifest();
        fixture.product.report = qa_report;
        const auto direct_qa = publish_directory(fixture.root / "direct", "qa", fixture.product);
        fixture.product.manifest = release.manifest();
        fixture.product.report = release_report;
        const auto direct_release = publish_directory(fixture.root / "direct", "qa", fixture.product);
        Assert::IsTrue(direct_qa.location.key != direct_release.location.key);

        const auto release_latest = dh::legacy::value_or_throw(artifact::measure(latest));
        Assert::IsTrue(release_latest != qa_latest);
        write(release_report, "altered report");
        const auto rejected = fixture.root / "rejected-export";
        Assert::ExpectException<std::runtime_error>(
            [&] { dh::legacy::value_or_throw(artifact::export_zip(release, rejected)); });
        Assert::IsFalse(fs::exists(rejected));
        Assert::ExpectException<std::runtime_error>([&] {
            dh::legacy::value_or_throw(artifact::publish_verified(release_provider, request, release));
        });
        Assert::IsTrue(dh::legacy::value_or_throw(artifact::measure(latest)) == release_latest);
        write(release_report, "release");
        write(fixture.stage / "game/artifact.pak", "altered after exporting");
        Assert::ExpectException<std::runtime_error>([&] {
            dh::legacy::value_or_throw(artifact::publish_verified(release_provider, request, release));
        });
        Assert::IsTrue(dh::legacy::value_or_throw(artifact::measure(latest)) == release_latest);
    }

    TEST_METHOD(CommitsBytesAndReplaysTheSameReceipt)
    {
        Fixture fixture;
        const auto &file = fixture.product.manifest.files.begin()->second;
        Assert::AreEqual("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                         file.sha256.c_str());
        Assert::IsTrue(file.bytes == 3);
        const auto first = publish_directory(fixture.store, "qa", fixture.product);
        artifact::DirectoryProvider provider(fixture.store);
        auto manifest = fixture.product.manifest;
        const auto rename = [&](std::string name) {
            manifest.logical_name = std::move(name);
            const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
            const artifact::PublicationRequest request{"qa", manifest.product, *manifest.origin.build,
                                                       manifest.logical_name};
            return dh::legacy::value_or_throw(artifact::publish_verified(provider, request, product));
        };
        const auto second = rename("Harbor-preview");
        const auto third = rename("Harbor-release");
        Assert::IsTrue(first.content == second.content && first.content == third.content);
        Assert::IsTrue(first.location.reference == third.location.reference);
        constexpr std::string_view existing_manifest =
            R"({"schema":2,"store":"qa","type":"unreal-selected-scene-pak","identity":{"engine":"unreal","role":"game","configuration":"development","platform":"windows","architecture":"x64","target":"Harbor","engine_build":"fixture-engine-build"},"files":[{"path":"game/artifact.pak","bytes":3,"sha256":"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}]})";
        const auto existing_key = dh::legacy::value_or_throw(artifact::sha256(existing_manifest));
        const auto existing_receipt = "{\"key\":" + artifact::json_string(existing_key) +
                                      ",\"manifest\":" + std::string(existing_manifest) + "}\n";
        Assert::IsTrue(first.location.key == existing_key);
        Assert::IsTrue(
            dh::legacy::value_or_throw(artifact::measure(dh::from_utf8(first.location.reference))).sha256 ==
            dh::legacy::value_or_throw(artifact::sha256(existing_receipt)));
        Assert::IsTrue(first.location.key == second.location.key &&
                       drop_directory(first) == drop_directory(second));
        Assert::IsTrue(dh::legacy::value_or_throw(
                           artifact::measure(drop_directory(first) / "files/game/artifact.pak")) == file);
        Assert::AreEqual(size_t{1}, complete_drops(fixture.store));

        const auto different_namespace = publish_directory(fixture.store, "release", fixture.product);
        Assert::IsTrue(first.location.key != different_namespace.location.key);
        Assert::IsTrue(first.content == different_namespace.content);
    }

    TEST_METHOD(UsesCanonicalIdentityAndFileEvidenceForNewDrops)
    {
        using namespace dh::build;
        Fixture fixture;
        fixture.product.manifest.origin.build = Identity{"test-engine",
                                                         BuildRole::Game,
                                                         BuildConfiguration::Development,
                                                         TargetPlatform::Windows,
                                                         Architecture::X64,
                                                         "Harbor",
                                                         "1"};
        const auto development = publish_directory(fixture.store, "qa", fixture.product);
        const auto repeat = publish_directory(fixture.store, "qa", fixture.product);
        Assert::IsTrue(development.location.key == repeat.location.key &&
                       drop_directory(development) == drop_directory(repeat));

        const auto assert_distinct = [&](const Identity &identity) {
            auto variant = fixture.product;
            variant.manifest.origin.build = identity;
            const auto committed = publish_directory(fixture.store, "qa", variant);
            Assert::IsTrue(development.location.key != committed.location.key);
            Assert::IsTrue(dh::legacy::value_or_throw(
                               artifact::measure(drop_directory(committed) / "files/game/artifact.pak")) ==
                           fixture.product.manifest.files.begin()->second);
            std::ifstream file(drop_directory(committed) / artifact::receipt_filename, std::ios::binary);
            const std::string receipt(std::istreambuf_iterator<char>{file}, {});
            Assert::IsTrue(receipt.find("\"schema\":2") != std::string::npos);
            Assert::IsTrue(receipt.find(dh::legacy::value_or_throw(artifact::identity_json(identity))) !=
                           std::string::npos);
        };
        const auto base = fixture.product.manifest.origin.build.value();
        auto variant = base;
        variant.configuration = BuildConfiguration::Shipping;
        assert_distinct(variant);
        variant.configuration = BuildConfiguration::DebugGame;
        assert_distinct(variant);
        variant = base;
        variant.target = "OtherTarget";
        assert_distinct(variant);
        variant = base;
        variant.engine_build = "2";
        assert_distinct(variant);
        fixture.product.manifest.origin.build->architecture = Architecture::Arm64;
        Assert::ExpectException<std::invalid_argument>(
            [&] { publish_directory(fixture.store, "qa", fixture.product); });
        fixture.product.manifest.origin.build = base;

        write(fixture.stage / "game/artifact.pak", "xyz");
        Assert::ExpectException<std::runtime_error>(
            [&] { publish_directory(fixture.store, "qa", fixture.product); });
        Assert::AreEqual(size_t{5}, complete_drops(fixture.store));
        Assert::IsTrue(dh::legacy::value_or_throw(
                           artifact::measure(drop_directory(development) / "files/game/artifact.pak")) ==
                       fixture.product.manifest.files.begin()->second);
    }

    TEST_METHOD(ReplaysHistoricalReceiptWithoutChangingIt)
    {
        using namespace dh::build;
        Fixture fixture;
        constexpr std::string_view historical_manifest =
            R"({"schema":1,"store":"qa","type":"unreal-win64-development-legacy-pak","files":[{"path":"game/artifact.pak","bytes":3,"sha256":"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}]})";
        const auto key = dh::legacy::value_or_throw(artifact::sha256(historical_manifest));
        const auto old_drop = fixture.store / key;
        const auto marker = old_drop / artifact::receipt_filename;
        fs::create_directories(old_drop / "files/game");
        write(old_drop / "files/game/artifact.pak", "abc");
        const auto historical_receipt = "{\"key\":" + artifact::json_string(key) +
                                        ",\"manifest\":" + std::string(historical_manifest) + "}\n";
        write(marker, historical_receipt);
        const auto old_evidence = dh::legacy::value_or_throw(artifact::measure(marker));

        fixture.product.legacy_schema1 = true;
        fixture.product.manifest.logical_name = "Harbor-legacy";
        fixture.product.manifest.origin.build = Identity{
            "test-engine",     BuildRole::Game, BuildConfiguration::Development, TargetPlatform::Windows,
            Architecture::X64, "Harbor",        "fixture-engine-build"};
        const auto result = publish_directory(fixture.store, "qa", fixture.product);
        Assert::IsTrue(result.location.key == key && drop_directory(result) == old_drop);
        Assert::IsTrue(dh::legacy::value_or_throw(artifact::measure(marker)) == old_evidence);
        Assert::AreEqual(size_t{1}, complete_drops(fixture.store));

        auto shipping = fixture.product;
        shipping.manifest.origin.build->configuration = BuildConfiguration::Shipping;
        shipping.legacy_schema1 = false;
        const auto qualified = publish_directory(fixture.store, "qa", shipping);
        Assert::IsTrue(qualified.location.key != key);
        write(marker, "{}");
        Assert::ExpectException<std::runtime_error>(
            [&] { publish_directory(fixture.store, "qa", fixture.product); });
        Assert::AreEqual(size_t{2}, complete_drops(fixture.store));
    }

    TEST_METHOD(RejectsMissingExtraAndTamperedSourceBytes)
    {
        Fixture fixture;
        const auto file = fixture.stage / "game/artifact.pak";
        const auto publish = [&] { publish_directory(fixture.store, "qa", fixture.product); };
        write(file, "xyz");
        Assert::ExpectException<std::runtime_error>(publish);
        fs::remove(file);
        Assert::ExpectException<std::runtime_error>(publish);
        write(file, "abc");
        write(fixture.stage / "extra.pak", "extra");
        Assert::ExpectException<std::runtime_error>(publish);
        Assert::AreEqual(size_t{0}, complete_drops(fixture.store));
    }

    TEST_METHOD(FailsClosedOnCommittedReceiptOrPayloadConflict)
    {
        Fixture fixture;
        auto receipt = publish_directory(fixture.store, "qa", fixture.product);
        write(drop_directory(receipt) / "files/game/artifact.pak", "xyz");
        const auto publish = [&] { publish_directory(fixture.store, "qa", fixture.product); };
        Assert::ExpectException<std::runtime_error>(publish);
        Assert::AreEqual(
            "3608bca1e44ea6c4d268eb6db02260269892c0b42b86bbf1e77a6fa16c3c9282",
            dh::legacy::value_or_throw(artifact::measure(drop_directory(receipt) / "files/game/artifact.pak"))
                .sha256.c_str());
        write(drop_directory(receipt) / "files/game/artifact.pak", "abc");
        write(drop_directory(receipt) / artifact::receipt_filename, "{}");
        Assert::ExpectException<std::runtime_error>(publish);
    }

    TEST_METHOD(InterruptionMidCopyLeavesOnlyUncommittedStateAndRetryRecovers)
    {
        Fixture fixture;
        const auto file = fixture.stage / "game/artifact.pak";
        write(file, std::string(3 * 1024 * 1024, 'x'));
        fixture.product.manifest.files.begin()->second = dh::legacy::value_or_throw(artifact::measure(file));
        const auto control = publish_directory(fixture.root / "control", "qa", fixture.product);
        unsigned calls = 0;
        Assert::ExpectException<std::runtime_error>([&] {
            publish_directory(fixture.store, "qa", fixture.product, [&] {
                if (++calls == 2)
                {
                    Assert::AreEqual(size_t{0}, complete_drops(fixture.store));
                    return dh::Result<void>::failure(
                        {dh::ErrorCode::Cancelled, "Test cancellation during copy"});
                }

                return dh::Result<void>::success();
            });
        });
        Assert::AreEqual(size_t{0}, complete_drops(fixture.store));

        const auto abandoned = fixture.store / ".darkhephy-staging-v1" / control.location.key;
        fs::create_directories(abandoned / "files/game");
        write(abandoned / "files/game/artifact.pak", "partial");
        write(abandoned / artifact::receipt_filename, "uncommitted");
        const auto different_key = fixture.store / ".darkhephy-staging-v1" / std::string(64, 'a');
        fs::create_directory(different_key);
        const auto recovered = publish_directory(fixture.store, "qa", fixture.product);
        Assert::IsFalse(fs::exists(abandoned));
        Assert::IsFalse(fs::exists(different_key));
        Assert::IsTrue(recovered.location.key == control.location.key);
        Assert::AreEqual(size_t{1}, complete_drops(fixture.store));
    }

    TEST_METHOD(ConcurrentPublishersConvergeOnOneCommit)
    {
        Fixture fixture;
        std::promise<void> copying;
        std::promise<void> resume;
        auto proceed = resume.get_future();
        auto first = std::async(std::launch::async, [&] {
            bool paused = false;
            return publish_directory(fixture.store, "qa", fixture.product, [&] {
                if (!paused)
                {
                    paused = true;
                    copying.set_value();
                    proceed.wait();
                }

                return dh::Result<void>::success();
            });
        });
        if (copying.get_future().wait_for(std::chrono::seconds(10)) != std::future_status::ready)
        {
            resume.set_value();
            first.get();
            Assert::Fail(L"Publisher did not reach the copy checkpoint");
        }

        auto second = std::async(std::launch::async,
                                 [&] { return publish_directory(fixture.store, "qa", fixture.product); });
        const auto second_status = second.wait_for(std::chrono::milliseconds(200));
        resume.set_value();
        Assert::IsTrue(second_status == std::future_status::timeout);
        Assert::IsTrue(first.get().location.key == second.get().location.key);
        Assert::AreEqual(size_t{1}, complete_drops(fixture.store));
    }

    TEST_METHOD(RejectsHardLinkedSourceAndUnownedStaging)
    {
        Fixture fixture;
        const auto link = fixture.root / "link.pak";
        fs::create_hard_link(fixture.stage / "game/artifact.pak", link);
        const auto publish = [&] { publish_directory(fixture.store, "qa", fixture.product); };
        Assert::ExpectException<std::invalid_argument>(publish);
        Assert::AreEqual(size_t{0}, complete_drops(fixture.store));

        fs::remove(link);
        const auto reserved = fixture.root / "another-store/.darkhephy-staging-v1";
        fs::create_directories(reserved);
        write(reserved / "existing", "keep");
        Assert::ExpectException<std::runtime_error>(
            [&] { publish_directory(reserved.parent_path(), "qa", fixture.product); });
        Assert::IsTrue(fs::is_regular_file(reserved / "existing"));
    }

    TEST_METHOD(RejectsEscapesAndUnsafeOrCollidingManifestPathsBeforeCreatingStore)
    {
        Fixture fixture;
        Assert::ExpectException<std::invalid_argument>([&] {
            dh::legacy::value_or_throw(
                artifact::resolve_destination(fixture.root, fixture.root, "../outside"));
        });
        Assert::ExpectException<std::invalid_argument>([&] {
            dh::legacy::value_or_throw(artifact::resolve_destination(fixture.root, fixture.stage, "store"));
        });
        const auto canonical_store = fs::canonical(fixture.root) / fixture.store.filename();
        Assert::IsTrue(dh::legacy::value_or_throw(artifact::resolve_destination(fixture.root, fixture.root,
                                                                                "store")) == canonical_store,
                       L"Resolve the existing parent canonically and preserve the new store name.");
        for (const auto *name : {"../escape", "C:/escape", "game\\file", "game//file", "game/CON.txt",
                                 "game/artifact.pak:ads", "game/Artifact.pak", "Game/extra.pak", "game"})
        {
            auto unsafe = fixture.product;
            unsafe.manifest.files.emplace(name, fixture.product.manifest.files.begin()->second);
            Assert::ExpectException<std::invalid_argument>(
                [&] { publish_directory(fixture.store, "qa", unsafe); });
            Assert::IsFalse(fs::exists(fixture.store));
        }
    }
};
} // namespace tests
