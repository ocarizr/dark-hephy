#include <CppUnitTest.h>
#include <artifacts/archive_replay.hpp>
#include <test_support/artifacts_test/archive_fixture.hpp>
#include <test_support/result_test/assertions.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
namespace
{
struct RecordedDrop
{
    artifact::ArchiveDropReceipt expected{"fixture-key", "{\"files\":[]}\n", "{\"previous_latest_sha256\":"};
    artifact::FileEvidence expected_archive{9, "fixture-digest"};
    std::string receipt = expected.serialize("null");
    std::string manifest = expected.manifest;
    artifact::FileEvidence archive = expected_archive;
    std::vector<std::string> entries{"receipt.json", "manifest.json", "payload.zip"};
    bool interrupted = false;
    size_t archive_reads = 0;

    dh::Result<std::optional<std::string>> verify()
    {
        const artifact::ArchiveReplayReadback readback{
            [&](size_t) { return dh::Result<std::string>::success(receipt); },
            [&](const auto &visit) {
                for (const auto &entry : entries)
                {
                    auto visited = visit(fs::path("drop") / entry);
                    if (!visited)
                    {
                        return visited;
                    }
                }

                return dh::Result<void>::success();
            },
            [&](size_t) { return dh::Result<std::string>::success(manifest); },
            [&] {
                ++archive_reads;
                if (interrupted || entries.size() < 3)
                {
                    return dh::Result<artifact::FileEvidence>::failure(
                        {dh::ErrorCode::IoFailure, "Interrupted readback"});
                }

                return dh::Result<artifact::FileEvidence>::success(archive);
            },
        };
        return artifact::verify_archive_replay(expected, expected_archive, readback, "payload.zip", "drop");
    }
};
} // namespace

TEST_CLASS(ArtifactPublicationPolicyTests)
{
  public:
    TEST_METHOD(CheckedReplayReturnsTheOriginalLatestPredecessor)
    {
        RecordedDrop store;
        const std::string predecessor(64, 'a');
        store.receipt = store.expected.serialize(dh::json_string(predecessor));
        Assert::IsTrue(dh::testing::expect_value(store.verify()) == predecessor);
        Assert::IsTrue(dh::testing::expect_value(store.verify()) == predecessor);
        Assert::AreEqual(size_t{2}, store.archive_reads);
    }

    TEST_METHOD(ReplayRejectsIncorrectReceiptManifestAndCommittedBytes)
    {
        RecordedDrop store;
        store.receipt = store.expected.serialize("false");
        Assert::IsFalse(store.verify().has_value());

        store.receipt = store.expected.serialize("null");
        store.manifest = "{}\n";
        Assert::IsFalse(store.verify().has_value());
        Assert::AreEqual(size_t{0}, store.archive_reads);

        store.manifest = store.expected.manifest;
        store.archive.sha256 = "different";
        Assert::IsFalse(store.verify().has_value());
        Assert::AreEqual(size_t{1}, store.archive_reads);
    }

    TEST_METHOD(ReplayRequiresCompleteReadbackAndCanRetry)
    {
        RecordedDrop store;
        store.entries.push_back("extra");
        Assert::IsFalse(store.verify().has_value());
        store.entries.pop_back();
        store.entries.pop_back();
        Assert::IsFalse(store.verify().has_value());
        Assert::AreEqual(size_t{1}, store.archive_reads);

        store.entries.push_back("payload.zip");
        store.interrupted = true;
        const auto failed = store.verify();
        Assert::IsTrue(failed.error_if() != nullptr);
        Assert::IsTrue(failed.error_if()->code == dh::ErrorCode::IoFailure);
        Assert::IsTrue(failed.error_if()->message == "Interrupted readback");
        store.interrupted = false;
        Assert::IsFalse(dh::testing::expect_value(store.verify()).has_value());
    }
};
} // namespace tests
