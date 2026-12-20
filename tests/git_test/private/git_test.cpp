#include "darkhephy/git/git_source.hpp"
#include <CppUnitTest.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh
{
TEST_CLASS(GitSourceTests)
{
  public:
    TEST_METHOD(MissingMetadataIsUnknown)
    {
        const auto result = source_control::inspect_git_workspace(std::filesystem::path(__FILE__), {});
        Assert::IsFalse(result.revision.has_value());
        Assert::IsTrue(result.cleanliness == source_control::Cleanliness::Unknown);
    }
};
} // namespace dh
