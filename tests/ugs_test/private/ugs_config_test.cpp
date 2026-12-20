#include <CppUnitTest.h>
#include <darkhephy/ugs/config.hpp>
#include <stdexcept>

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
        const auto proposed = configure_ugs_archive(before, project, archive, UgsArchiveSyntax::Modern);
        Assert::IsTrue(proposed.starts_with(before));
        Assert::IsTrue(proposed.find("+Archives=(Name=\"Editor\", Type=\"Editor\", "
                                     "DepotPath=\"//Depot/Binaries/Editor.zip\")") != std::string::npos);
        Assert::AreEqual(proposed, configure_ugs_archive(proposed, project, archive));
        Assert::ExpectException<std::invalid_argument>(
            [&] { configure_ugs_archive(proposed, project, "//Depot/Binaries/Other.zip"); });
    }

    TEST_METHOD(UgsArchiveConfigurationRejectsDuplicateAndMisplacedEditorChannels)
    {
        using namespace dh::ugs;
        constexpr auto project = "//Depot/Main/Game/Game.uproject";
        constexpr auto archive = "//Depot/Binaries/Editor.zip";
        constexpr auto legacy = "[//Depot/Main/Game/Game.uproject]\n"
                                "ZippedBinariesPath=//Depot/Binaries/Editor.zip\n";
        Assert::AreEqual(std::string(legacy), configure_ugs_archive(legacy, project, archive));
        Assert::ExpectException<std::invalid_argument>([&] {
            configure_ugs_archive(std::string(legacy) +
                                      "+Archives=(Name=Editor, DepotPath=//Depot/Binaries/Editor.zip)\n",
                                  project, archive);
        });
        Assert::ExpectException<std::invalid_argument>(
            [&] { configure_ugs_archive(legacy, "//Depot/Other/Game/Game.uproject", archive); });
    }
};
} // namespace tests
