#include <CppUnitTest.h>
#include <fstream>
#include <git/source.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh
{
TEST_CLASS(GitSourceTests)
{
  public:
    TEST_METHOD(HeadReportsAbsenceSeparatelyFromUnreadableMetadata)
    {
        const auto root = std::filesystem::path(__FILE__);
        const auto absent = source_control::git_head_revision(root.parent_path() / "no-repository-fixture");
        Assert::IsTrue(absent.value_if() && !absent.value_if()->has_value());
        const auto inaccessible = source_control::git_head_revision(root);
        Assert::IsTrue(inaccessible.error_if() && inaccessible.error_if()->code == ErrorCode::IoFailure);
    }

    TEST_METHOD(MissingMetadataIsUnknown)
    {
        const auto result = source_control::inspect_git_workspace(std::filesystem::path(__FILE__), {});
        Assert::IsFalse(result.revision.has_value());
        Assert::IsTrue(result.cleanliness == source_control::Cleanliness::Unknown);
    }
};
} // namespace dh
