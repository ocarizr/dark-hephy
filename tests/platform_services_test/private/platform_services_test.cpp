#include <CppUnitTest.h>
#include <darkhephy/platform_contracts/effects.hpp>
#include <darkhephy/platform_contracts/files.hpp>
#include <fstream>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace dh::platform
{
namespace fs = std::filesystem;

namespace
{
struct Workspace
{
    fs::path root = fs::temp_directory_path() /
                    ("darkhephy-platform-" + std::to_string(WallClock::now().time_since_epoch().count()));

    Workspace()
    {
        fs::create_directory(root);
    }

    ~Workspace()
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
};
} // namespace

TEST_CLASS(PlatformStorage)
{
  public:
    TEST_METHOD(RenamePreservesAnExistingDestinationAndCanRecover)
    {
        Workspace workspace;
        const auto from = workspace.root / "from";
        const auto to = workspace.root / "to";
        std::ofstream{from} << "new";
        std::ofstream{to} << "old";
        Assert::IsTrue(static_cast<bool>(move_file(from, to, false)));
        Assert::IsTrue(read_file(to, "test") == "old");
        Assert::IsTrue(read_file(from, "test") == "new");
        Assert::IsFalse(static_cast<bool>(move_file(from, to, true)));
        Assert::IsTrue(read_file(to, "test") == "new");
        Assert::IsFalse(fs::exists(from));
    }

    TEST_METHOD(LockCanBeReacquiredAfterTheOwnerCloses)
    {
        Workspace workspace;
        std::error_code error;
        const auto path = workspace.root / "lock";
        auto owner = ExclusiveFileLock::try_open(path, error);
        Assert::IsTrue(owner && !error);
        Assert::IsTrue(!ExclusiveFileLock::try_open(path, error) && error);
        owner.reset();
        Assert::IsTrue(ExclusiveFileLock::try_open(path, error) && !error);
    }
};
} // namespace dh::platform
