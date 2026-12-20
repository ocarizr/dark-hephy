#include "darkhephy/perforce/perforce_source.hpp"
#include <CppUnitTest.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh
{
TEST_CLASS(PerforceSnapshotTests)
{
  public:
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
