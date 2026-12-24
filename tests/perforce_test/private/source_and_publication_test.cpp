#include "command_binding.hpp"
#include "tagged_response.hpp"
#include <CppUnitTest.h>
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
} // namespace dh
