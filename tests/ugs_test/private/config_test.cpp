#include <CppUnitTest.h>
#include <test_support/result_test/assertions.hpp>
#include <ugs/config.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
TEST_CLASS(UgsConfig)
{
  public:
    TEST_METHOD(UgsArchiveConfigurationPreservesSettingsAndIsIdempotent)
    {
        using namespace dh::ugs;
        constexpr auto project = "//Depot/Main/Game/Game.uproject";
        constexpr auto archive = "//Depot/Binaries/Editor.zip";
        constexpr auto before = "\xef\xbb\xbf[Options]\r\nVersionToLastCodeChange=true\r\n";
        const auto proposed = dh::testing::expect_value(
            configure_ugs_archive(before, project, archive, UgsArchiveSyntax::Modern));
        Assert::IsTrue(proposed.starts_with(before));
        Assert::IsTrue(proposed.find("+Archives=(Name=\"Editor\", Type=\"Editor\", "
                                     "DepotPath=\"//Depot/Binaries/Editor.zip\")") != std::string::npos);
        Assert::AreEqual(proposed,
                         dh::testing::expect_value(configure_ugs_archive(proposed, project, archive)));
        const auto conflict = configure_ugs_archive(proposed, project, "//Depot/Binaries/Other.zip");
        Assert::IsTrue(conflict.error_if() != nullptr);
        Assert::IsTrue(conflict.error_if()->code == dh::ErrorCode::InvalidInput);
    }

    TEST_METHOD(UgsArchiveConfigurationRejectsDuplicateAndMisplacedEditorChannels)
    {
        using namespace dh::ugs;
        constexpr auto project = "//Depot/Main/Game/Game.uproject";
        constexpr auto archive = "//Depot/Binaries/Editor.zip";
        constexpr auto legacy = "[//Depot/Main/Game/Game.uproject]\n"
                                "ZippedBinariesPath=//Depot/Binaries/Editor.zip\n";
        Assert::AreEqual(std::string(legacy),
                         dh::testing::expect_value(configure_ugs_archive(legacy, project, archive)));
        const auto duplicate = configure_ugs_archive(
            std::string(legacy) + "+Archives=(Name=Editor, DepotPath=//Depot/Binaries/Editor.zip)\n", project,
            archive);
        Assert::IsTrue(duplicate.error_if() != nullptr);
        Assert::IsTrue(duplicate.error_if()->code == dh::ErrorCode::InvalidInput);
        const auto misplaced = configure_ugs_archive(legacy, "//Depot/Other/Game/Game.uproject", archive);
        Assert::IsTrue(misplaced.error_if() != nullptr);
        Assert::IsTrue(misplaced.error_if()->code == dh::ErrorCode::InvalidInput);
    }
};
} // namespace tests
