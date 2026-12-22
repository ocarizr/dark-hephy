#include <CppUnitTest.h>
#include <artifacts/archive_replay.hpp>
#include <test_support/artifacts_test/artifact_fixture.hpp>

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

    std::optional<std::string> verify()
    {
        const artifact::ArchiveReplayReadback readback{
            [&](size_t) { return receipt; },
            [&](const auto &visit) {
                for (const auto &entry : entries)
                {
                    visit(fs::path("drop") / entry);
                }
            },
            [&](size_t) { return manifest; },
            [&] {
                ++archive_reads;
                if (interrupted || entries.size() < 3)
                {
                    throw std::runtime_error("Interrupted readback");
                }

                return archive;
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
        Assert::IsTrue(store.verify() == predecessor);
        Assert::IsTrue(store.verify() == predecessor);
        Assert::AreEqual(size_t{2}, store.archive_reads);
    }

    TEST_METHOD(ReplayRejectsIncorrectReceiptManifestAndCommittedBytes)
    {
        RecordedDrop store;
        store.receipt = store.expected.serialize("false");
        Assert::ExpectException<std::runtime_error>([&] { store.verify(); });

        store.receipt = store.expected.serialize("null");
        store.manifest = "{}\n";
        Assert::ExpectException<std::runtime_error>([&] { store.verify(); });
        Assert::AreEqual(size_t{0}, store.archive_reads);

        store.manifest = store.expected.manifest;
        store.archive.sha256 = "different";
        Assert::ExpectException<std::runtime_error>([&] { store.verify(); });
        Assert::AreEqual(size_t{1}, store.archive_reads);
    }

    TEST_METHOD(ReplayRequiresCompleteReadbackAndCanRetry)
    {
        RecordedDrop store;
        store.entries.push_back("extra");
        Assert::ExpectException<std::runtime_error>([&] { store.verify(); });
        store.entries.pop_back();
        store.entries.pop_back();
        Assert::ExpectException<std::runtime_error>([&] { store.verify(); });
        Assert::AreEqual(size_t{1}, store.archive_reads);

        store.entries.push_back("payload.zip");
        store.interrupted = true;
        Assert::ExpectException<std::runtime_error>([&] { store.verify(); });
        store.interrupted = false;
        Assert::IsFalse(store.verify().has_value());
    }
};
} // namespace tests
