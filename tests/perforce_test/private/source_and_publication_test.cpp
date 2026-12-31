#include "command_binding.hpp"
#include "publication_detail.hpp"
#include "tagged_response.hpp"
#include <CppUnitTest.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <fstream>
#include <perforce/source.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh
{
TEST_CLASS(PerforceSnapshotTests)
{
  public:
    TEST_METHOD(TaggedReadOwnsSafeErrorsAndPreservesNoMatches)
    {
        using namespace dh::source_control::detail;
        const std::string_view keys[]{"depotFile", "desc"};
        const auto ok =
            parse_response("{\"depotFile\":\"//seed/main/file\",\"desc\":\"view\\nentry\"}\n", keys, false);
        Assert::IsTrue(ok.value_if() && ok.value_if()->size() == 1);
        Assert::IsTrue(ok.value_if()->front().at("desc") == "view\nentry");
        const auto absent =
            parse_response("{\"severity\":2,\"generic\":17,\"data\":\"private-token\"}\n", keys, true);
        Assert::IsTrue(absent.value_if() && absent.value_if()->empty());
        const auto rejected =
            parse_response("{\"severity\":2,\"generic\":17,\"data\":\"private-token\"}\n", keys, false);
        Assert::IsTrue(rejected.error_if() && rejected.error_if()->code == ErrorCode::DependencyFailure);
        Assert::IsTrue(rejected.error_if()->message.find("private-token") == std::string::npos);
        const auto truncated = parse_response("{\"data\":\"private-token\"}", keys, false);
        Assert::IsTrue(truncated.error_if() && truncated.error_if()->code == ErrorCode::InvalidInput);
        Assert::IsTrue(truncated.error_if()->message.find("private-token") == std::string::npos);
    }

    TEST_METHOD(NumericEvidenceRejectsIncompleteOrOutOfRangeFields)
    {
        using namespace dh::source_control::detail;
        for (const auto value : {"", "0", "-2", "2x", "9223372036854775808"})
        {
            const auto invalid = number(value);
            Assert::IsTrue(invalid.error_if() && invalid.error_if()->code == ErrorCode::DependencyFailure);
        }

        const auto valid = number("9223372036854775807");
        Assert::IsTrue(valid.value_if() && *valid.value_if() == 9223372036854775807LL);
    }

    TEST_METHOD(PerforceIdentityUsesTheSyncedRevisionAndTheLastCodeChange)
    {
        using namespace dh::source_control;
        const Revisions have{{"//Harbor/Main/Game/Game.uproject", {1, 3}},
                             {"//Harbor/Main/Game/Content/Map.umap", {1, 8}}};
        const Revisions expected = have;
        const auto source = qualify_snapshot(have, expected, 8, 3, false);
        Assert::IsTrue(source.state == State::Verified);
        Assert::IsTrue(source.change == 8 && source.code_change == 3);
        Assert::IsTrue(source.revision() == "8");
    }

    TEST_METHOD(PerforceIdentityRefusesPartialMixedAndLocallyModifiedSnapshots)
    {
        using namespace dh::source_control;
        const Revisions expected{{"//Harbor/Main/Game/Game.uproject", {2, 8}},
                                 {"//Harbor/Main/Game/Content/Map.umap", {1, 7}}};
        auto have = expected;
        have.erase("//Harbor/Main/Game/Content/Map.umap");
        Assert::IsTrue(qualify_snapshot(have, expected, 8, 8, false).state == State::Inconsistent);
        have = expected;
        have.at("//Harbor/Main/Game/Game.uproject") = {1, 3};
        Assert::IsFalse(qualify_snapshot(have, expected, 8, 8, false).revision().has_value());
        Assert::IsTrue(qualify_snapshot(expected, expected, 8, 8, true).state == State::Modified);
    }
};

namespace
{
using source_control::detail::ArchiveEvidence;
using source_control::detail::Client;
namespace fs = std::filesystem;

constexpr auto depot_path = "//Fixture/Binaries/Editor.zip";
constexpr auto archive_bytes = "fixture-archive-A";
constexpr auto changed_bytes = "fixture-archive-B";

void write_bytes(const fs::path &path, std::string_view bytes)
{
    std::ofstream file(path, std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    file.close();
    Assert::IsTrue(file.good());
}

struct PublicationFixture
{
    const fs::path root = fs::temp_directory_path() /
                          ("darkhephy-p4-submit-" +
                           std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const fs::path archive = root / "export" / "Editor.zip";
    const fs::path depot_file = root / "depot.zip";
    Client client{[this](const auto &request) { return launch(request); }};
    ArchiveEvidence evidence{{41, 43, std::string(64, 'a'), std::string(64, 'b')}, {}};
    bool cancel_at_head_recheck = false;
    bool cancelled = false;
    bool lose_reply = false;
    int heads_read = 0;
    int pending_scopes_read = 0;
    int submits = 0;
    int readbacks = 0;

    PublicationFixture()
    {
        Assert::IsTrue(fs::create_directory(root));
        client.root = root / "mapped";
        client.publication_file = client.root / archive.filename();
        client.user = "fixture-publisher";
        client.name = "fixture-client";
        Assert::IsTrue(fs::create_directory(client.root));
        Assert::IsTrue(fs::create_directory(archive.parent_path()));
        write_bytes(archive, archive_bytes);
        write_bytes(client.publication_file, archive_bytes);
        const auto measured = artifacts::measure(archive);
        Assert::IsTrue(measured.value_if() != nullptr);
        evidence.file = *measured.value_if();
    }

    ~PublicationFixture()
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }

    Result<std::string> publish(std::string_view attempt)
    {
        heads_read = 0;
        const auto checkpoint = [this] {
            if (cancelled)
            {
                return Result<void>::failure({ErrorCode::Cancelled, "Run cancelled"});
            }

            return Result<void>::success();
        };
        return source_control::detail::publish_bound_archive(client, depot_path, archive, evidence,
                                                             root / attempt, checkpoint);
    }

    std::string fetch_head()
    {
        ++heads_read;
        if (cancel_at_head_recheck && heads_read == 2)
        {
            cancelled = true;
        }

        std::string row = R"({"depotFile":"//Fixture/Binaries/Editor.zip")";
        if (fs::exists(depot_file))
        {
            row += R"(,"headRev":"1","headChange":"19","headAction":"add")";
        }

        return row + "}\n";
    }

    std::string read(std::span<const std::string> args)
    {
        if (args.front() == "fstat")
        {
            Assert::IsTrue(args.back() == depot_path);
            return fetch_head();
        }

        if (args.front() == "opened")
        {
            if (args.size() != 1)
            {
                Assert::IsTrue(std::ranges::equal(args, std::array{"opened", "-c", "19"}));
                ++pending_scopes_read;
            }

            return R"({"depotFile":"//Fixture/Binaries/Editor.zip","action":"add","change":"19"})"
                   "\n";
        }

        if (args.front() == "change")
        {
            Assert::IsTrue(std::ranges::equal(args, std::array{"change", "-o", "19"}));
            return R"({"Status":"pending","User":"fixture-publisher","Client":"fixture-client","Description":")" +
                   source_control::detail::description(evidence) + "\"}\n";
        }

        Assert::IsTrue(std::ranges::equal(args, std::array{"describe", "-s", "19"}));
        return R"({"change":"19","status":"submitted","user":"fixture-publisher","client":"fixture-client",)"
               R"("depotFile0":"//Fixture/Binaries/Editor.zip","rev0":"1","desc":")" +
               source_control::detail::description(evidence) + "\"}\n";
    }

    Result<int> write(std::span<const std::string> args)
    {
        if (args.front() == "submit")
        {
            Assert::IsTrue(std::ranges::equal(args, std::array{"submit", "-c", "19"}));
            ++submits;
            Assert::IsTrue(fs::copy_file(client.publication_file, depot_file));
            if (lose_reply)
            {
                return Result<int>::failure({ErrorCode::IoFailure, "private submit reply"});
            }

            return Result<int>::success(0);
        }

        Assert::IsTrue(args.size() == 5 && args[0] == "print" && args[1] == "-q" && args[2] == "-o" &&
                       args[4] == std::string(depot_path) + "#1");
        ++readbacks;
        const auto destination = platform::path_from_utf8(args[3]);
        Assert::IsTrue(destination.value_if() != nullptr);
        Assert::IsTrue(fs::copy_file(depot_file, *destination.value_if()));
        return Result<int>::success(0);
    }

    Result<int> launch(const platform::ProcessRequest &request)
    {
        Assert::IsTrue(request.arguments.size() > 6);
        const auto args = request.arguments.subspan(6);
        if (request.private_response.empty())
        {
            return write(args);
        }

        Assert::IsTrue(args.size() > 2 && args[0] == "-ztag" && args[1] == "-Mj");
        const auto response = read(args.subspan(2));
        Assert::IsTrue(response.size() < request.private_response.size());
        std::memcpy(request.private_response.data(), response.data(), response.size());
        return Result<int>::success(0);
    }
};

void expect_pre_submit_stop(PublicationFixture &fixture)
{
    fixture.cancel_at_head_recheck = true;
    const auto result = fixture.publish("stopped");
    Assert::IsTrue(fixture.cancelled);
    Assert::AreEqual(0, fixture.submits);
    Assert::AreEqual(2, fixture.heads_read);
    Assert::AreEqual(0, fixture.readbacks);
    Assert::IsTrue(result.error_if() && result.error_if()->code == ErrorCode::Cancelled);
    Assert::IsTrue(result.error_if()->message == "Run cancelled");
    Assert::IsFalse(fs::exists(fixture.depot_file));
    const auto staged =
        platform::read_file(fixture.client.publication_file, "Cannot read staged fixture archive");
    Assert::IsTrue(staged.value_if() && *staged.value_if() == archive_bytes);
}

void expect_receipt(const Result<std::string> &result, const ArchiveEvidence &evidence, bool reused)
{
    Assert::IsTrue(result.value_if() != nullptr);
    const auto &receipt = *result.value_if();
    Assert::IsTrue(receipt.find("\"revision\":1,\"submit_changelist\":19,") != receipt.npos);
    Assert::IsTrue(receipt.find("\"sha256\":\"" + evidence.file.sha256 + '"') != receipt.npos);
    Assert::IsTrue(receipt.find("\"bytes\":" + std::to_string(evidence.file.bytes) + ',') != receipt.npos);
    Assert::IsTrue(receipt.ends_with(reused ? "\"reused\":true}\n" : "\"reused\":false}\n"));
}
} // namespace

TEST_CLASS(PerforcePublicationTests)
{
  public:
    TEST_METHOD(StopAfterHeadRecheckCannotSubmit)
    {
        PublicationFixture fixture;
        expect_pre_submit_stop(fixture);
    }

    TEST_METHOD(RetryVerifiesRetainedPendingBytesBeforeOneSubmit)
    {
        PublicationFixture fixture;
        expect_pre_submit_stop(fixture);
        Assert::AreEqual(1, fixture.pending_scopes_read);
        fixture.cancelled = false;
        fixture.cancel_at_head_recheck = false;
        write_bytes(fixture.client.publication_file, changed_bytes);
        const auto rejected = fixture.publish("tampered");
        Assert::IsTrue(rejected.error_if() && rejected.error_if()->code == ErrorCode::DependencyFailure);
        Assert::IsTrue(rejected.error_if()->message ==
                       "Perforce pending change does not belong to this exact upload");
        Assert::AreEqual(0, fixture.submits);

        write_bytes(fixture.client.publication_file, archive_bytes);
        expect_receipt(fixture.publish("retry"), fixture.evidence, false);
        Assert::AreEqual(2, fixture.pending_scopes_read);
        Assert::AreEqual(1, fixture.submits);
        Assert::AreEqual(1, fixture.readbacks);
    }

    TEST_METHOD(LostSubmitReplyRequiresExactReadbackAndRetryDoesNotResubmit)
    {
        PublicationFixture fixture;
        fixture.lose_reply = true;
        expect_receipt(fixture.publish("lost-reply"), fixture.evidence, false);
        Assert::AreEqual(1, fixture.submits);
        Assert::AreEqual(1, fixture.readbacks);

        write_bytes(fixture.depot_file, changed_bytes);
        const auto rejected = fixture.publish("different-readback");
        Assert::IsTrue(rejected.error_if() && rejected.error_if()->code == ErrorCode::DependencyFailure);
        Assert::IsTrue(rejected.error_if()->message ==
                       "Perforce readback differs from trusted submission evidence");
        Assert::AreEqual(1, fixture.submits);

        write_bytes(fixture.depot_file, archive_bytes);
        expect_receipt(fixture.publish("replay"), fixture.evidence, true);
        Assert::AreEqual(1, fixture.submits);
        Assert::AreEqual(3, fixture.readbacks);
    }
};
} // namespace dh
