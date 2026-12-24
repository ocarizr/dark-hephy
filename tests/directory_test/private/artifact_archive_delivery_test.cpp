#include "publication_fixture.hpp"
#include <CppUnitTest.h>
#include <future>
#include <test_support/result_test/assertions.hpp>
#include <thread>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
namespace
{
struct ArchiveStore
{
    Fixture fixture;
    const fs::path shared = environment_path(L"DARKHEPHY_QA_TEST_SHARE");
    const fs::path alias = environment_path(L"DARKHEPHY_TEST_ARCHIVE_SHARE_ALIAS");
    const fs::path parent = shared.empty() ? fixture.root : shared;
    const artifact::Manifest manifest = fixture.product.manifest;
    const artifact::VerifiedProduct product =
        artifact::testing::ProductFixture::verified(manifest, fixture.stage);
    const artifact::ZipExport archive =
        dh::testing::expect_value(artifact::export_zip(product, fixture.root / "exports"));

    fs::path destination(const fs::path &path = {}) const
    {
        const auto root = path.empty() ? parent / "archive-store" : path;
        const auto spelling = root.generic_u8string();
        return dh::testing::expect_value(
            artifact::resolve_destination(fixture.root, path.empty() ? parent : root.parent_path(),
                                          std::string(spelling.begin(), spelling.end())));
    }

    static dh::Result<artifact::Receipt> publish(const artifact::VerifiedProduct &source,
                                                 const artifact::ZipExport &zip, const fs::path &destination,
                                                 artifact::ArchivePublication options,
                                                 const std::function<dh::Result<void>()> &checkpoint = {})
    {
        artifact::DirectoryProvider provider(destination, &zip);
        const artifact::PublicationRequest request{"qa", source.manifest().product,
                                                   *source.manifest().origin.build,
                                                   source.manifest().logical_name, options};
        return artifact::publish_verified(provider, request, source, checkpoint);
    }
};
} // namespace

TEST_CLASS(ArtifactArchiveDeliveryTests)
{
  public:
    TEST_METHOD(PublishesArchiveToDirectory)
    {
        const ArchiveStore setup;
        const auto &[fixture, shared, alias, parent, manifest, product, archive] = setup;
        const auto store = setup.destination(environment_path(L"DARKHEPHY_TEST_ARCHIVE_STORE"));
        Assert::IsFalse(fs::exists(store));
        using artifact::DirectoryTransfer;
        const artifact::ArchivePublication copy{DirectoryTransfer::Copy, true};
        dh::testing::expect_failure(ArchiveStore::publish(product, archive, fixture.stage / "bad", copy));
        Assert::IsFalse(fs::exists(fixture.stage / "bad"));

        const auto first = dh::testing::expect_value(ArchiveStore::publish(product, archive, store, copy));
        const auto drop = drop_directory(first);
        const auto latest = store / "latest.json";
        const auto initial_latest = dh::testing::expect_value(artifact::measure(latest));
        const auto expected = "{\"schema\":1,\"key\":\"" + first.location.key + "\",\"receipt\":\"builds/" +
                              first.location.key + "/receipt.json\"}\n";
        Assert::IsTrue(drop.parent_path().filename() == "builds" && drop.filename() == first.location.key);
        Assert::IsTrue(initial_latest.sha256 == dh::testing::expect_value(artifact::sha256(expected)));
        Assert::IsTrue(dh::testing::expect_value(artifact::measure(drop / archive.path.filename())) ==
                       archive.archive);
        Assert::IsTrue(fs::is_regular_file(drop / "manifest.json") && fs::is_regular_file(archive.path));
        const auto alternate = alias.empty() ? store : alias / "archive-store";
        if (!alias.empty())
        {
            const auto unc = alternate.generic_u8string();
            const auto allowed = dh::testing::expect_value(
                artifact::resolve_destination(fixture.root, alias, std::string(unc.begin(), unc.end())));
            Assert::IsTrue(fs::equivalent(allowed, store));
            const auto aliases = artifact::contains_physical_path(alternate, store / "builds");
            Assert::IsTrue(aliases && *aliases.value_if());
        }

        Assert::IsTrue(dh::testing::expect_value(ArchiveStore::publish(product, archive, alternate, copy))
                           .location.key == first.location.key);
    }

    TEST_METHOD(ArchiveMoveRecoversWithoutRegressingLatestAndRejectsCorruption)
    {
        ArchiveStore setup;
        auto &[fixture, shared, alias, parent, manifest, product, archive] = setup;
        const auto store = setup.destination();
        const auto alternate = alias.empty() ? store : alias / "archive-store";
        const artifact::ArchivePublication copy{artifact::DirectoryTransfer::Copy, true};
        const artifact::ArchivePublication move{artifact::DirectoryTransfer::Move, true};
        const auto first = dh::testing::expect_value(ArchiveStore::publish(product, archive, store, copy));
        const auto drop = drop_directory(first);
        const auto latest = store / "latest.json";
        const auto initial_latest = dh::testing::expect_value(artifact::measure(latest));
        auto renamed = manifest;
        renamed.logical_name = "Harbor-release";
        const auto renamed_product = artifact::testing::ProductFixture::verified(renamed, fixture.stage);
        const auto renamed_archive =
            dh::testing::expect_value(artifact::export_zip(renamed_product, fixture.root / "renamed"));
        Assert::IsTrue(archive.content == renamed_archive.content);
        dh::testing::expect_operation_failure(
            ArchiveStore::publish(renamed_product, renamed_archive, store, move));
        Assert::IsTrue(fs::exists(renamed_archive.path));
        Assert::IsTrue(dh::testing::expect_value(artifact::measure(latest)) == initial_latest);

        write(fixture.stage / "game/artifact.pak", "next build");
        auto changed = manifest;
        changed.files.begin()->second =
            dh::testing::expect_value(artifact::measure(fixture.stage / "game/artifact.pak"));
        const auto next_product = artifact::testing::ProductFixture::verified(changed, fixture.stage);
        const auto next_archive =
            dh::testing::expect_value(artifact::export_zip(next_product, fixture.root / "next"));
        dh::testing::expect_operation_failure(
            ArchiveStore::publish(next_product, next_archive, store, move, [&] {
                if (std::distance(fs::directory_iterator(store / "builds"), fs::directory_iterator{}) == 2)
                {
                    return dh::Result<void>::failure(
                        {dh::ErrorCode::Cancelled,
                         "Test interruption after immutable commit and before latest"});
                }

                return dh::Result<void>::success();
            }));
        Assert::IsTrue(fs::exists(next_archive.path));
        Assert::IsTrue(dh::testing::expect_value(artifact::measure(latest)) == initial_latest);
        const auto orphan = store / ".darkhephy-staging-v1" / std::string(64, 'f');
        fs::create_directory(orphan);
        write(orphan / "partial.zip", "incomplete");
        const auto next =
            dh::testing::expect_value(ArchiveStore::publish(next_product, next_archive, alternate, move));
        Assert::IsFalse(next.location.export_cleanup_pending);
        Assert::IsFalse(fs::exists(next_archive.path));
        Assert::IsFalse(fs::exists(orphan));
        Assert::IsTrue(dh::testing::expect_value(artifact::measure(fixture.stage / "game/artifact.pak")) ==
                       changed.files.begin()->second);
        Assert::IsTrue(
            dh::testing::expect_value(ArchiveStore::publish(next_product, next_archive, store, move))
                .location.key == next.location.key);
        const auto advanced = dh::testing::expect_value(artifact::measure(latest));
        Assert::IsTrue(initial_latest != advanced);
        Assert::IsTrue(
            dh::testing::expect_value(ArchiveStore::publish(product, archive, store, copy)).location.key ==
            first.location.key);
        Assert::IsTrue(dh::testing::expect_value(artifact::measure(latest)) == advanced);

        // Corruption is detected on replay and cannot promote a drop or delete the export.
        write(drop / archive.path.filename(), "tampered");
        dh::testing::expect_operation_failure(ArchiveStore::publish(product, archive, store, move));
        Assert::IsTrue(fs::exists(archive.path));
        Assert::IsTrue(dh::testing::expect_value(artifact::measure(latest)) == advanced);

        write(renamed_archive.path, "tampered");
        dh::testing::expect_operation_failure(
            ArchiveStore::publish(renamed_product, renamed_archive, parent / "tamper-store", copy));
        Assert::IsFalse(fs::exists(parent / "tamper-store" / "latest.json"));
        Assert::IsTrue(fs::is_empty(parent / "tamper-store" / "builds"));
    }

    TEST_METHOD(ArchivePublishersContendAndConvergeWithoutLatest)
    {
        const ArchiveStore setup;
        const auto &[fixture, shared, alias, parent, manifest, product, archive] = setup;
        const auto no_latest = parent / "no-latest";
        const auto independent = archive;
        std::promise<void> committing;
        std::promise<void> resume;
        auto proceed = resume.get_future();
        auto publisher = std::async(std::launch::async, [&] {
            bool paused = false;
            return dh::testing::expect_value(ArchiveStore::publish(product, independent, no_latest, {}, [&] {
                if (!paused)
                {
                    paused = true;
                    committing.set_value();
                    proceed.wait();
                }

                return dh::Result<void>::success();
            }));
        });
        if (committing.get_future().wait_for(std::chrono::seconds(10)) != std::future_status::ready)
        {
            resume.set_value();
            publisher.get();
            Assert::Fail(L"Archive publisher did not reach the transfer checkpoint");
        }

        const auto alternate_no_latest = alias.empty() ? no_latest : alias / "no-latest";
        auto contender = std::async(std::launch::async, [&] {
            return dh::testing::expect_value(
                ArchiveStore::publish(product, independent, alternate_no_latest, {}));
        });
        const auto contention = contender.wait_for(std::chrono::milliseconds(200));
        resume.set_value();
        Assert::IsTrue(contention == std::future_status::timeout);
        Assert::IsTrue(publisher.get().location.key == contender.get().location.key);
        Assert::IsFalse(fs::exists(no_latest / "latest.json"));
    }
};
} // namespace tests
