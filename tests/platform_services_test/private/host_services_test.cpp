#include <CppUnitTest.h>
#include <fstream>
#include <platform_contracts/bounded_metadata.hpp>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/files.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/process.hpp>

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
        {
            const auto contents = read_file(to, "test");
            Assert::IsTrue(contents.value_if() && *contents.value_if() == "old");
        }
        {
            const auto contents = read_file(from, "test");
            Assert::IsTrue(contents.value_if() && *contents.value_if() == "new");
        }
        Assert::IsFalse(static_cast<bool>(move_file(from, to, true)));
        {
            const auto contents = read_file(to, "test");
            Assert::IsTrue(contents.value_if() && *contents.value_if() == "new");
        }
        Assert::IsFalse(fs::exists(from));
    }

    TEST_METHOD(ReadFailureUsesTheCallerDiagnostic)
    {
        Workspace workspace;
        const auto outcome = read_file(workspace.root / "sensitive-leaf", "Cannot read fixture input");
        Assert::IsTrue(outcome.error_if() && outcome.error_if()->code == ErrorCode::IoFailure);
        Assert::IsTrue(outcome.error_if()->message == "Cannot read fixture input");
    }

    TEST_METHOD(FileReadPreservesBinaryAndEmptyContent)
    {
        Workspace workspace;
        const auto file = workspace.root / "input";
        const std::string content("a\0b\r\n", 5);
        std::ofstream(file, std::ios::binary).write(content.data(), content.size());
        const auto read = read_file(file, "Cannot read input");
        Assert::IsTrue(read.value_if() && *read.value_if() == content);
        std::ofstream{file}.close();
        const auto empty = read_file(file, "Cannot read input");
        Assert::IsTrue(empty.value_if() && empty.value_if()->empty());
    }

    TEST_METHOD(MetadataReadTrimsBomAndRejectsMissingFile)
    {
        Workspace workspace;
        const auto file = workspace.root / "metadata";
        const auto absent = read_metadata(file);
        Assert::IsTrue(absent.error_if() && absent.error_if()->code == ErrorCode::IoFailure);
        std::ofstream(file, std::ios::binary) << "\xEF\xBB\xBF"
                                                 "value";
        const auto read = read_metadata(file);
        Assert::IsTrue(read.value_if() && *read.value_if() == "value");
    }

    TEST_METHOD(PathConversionChecksEncodingWithoutEchoingInput)
    {
        const auto path = path_from_utf8("Caf\xC3\xA9/Build");
        Assert::IsTrue(path.value_if() != nullptr);
        const auto text = path_to_utf8(*path.value_if());
        Assert::IsTrue(text.value_if() && *text.value_if() == "Caf\xC3\xA9/Build");
        const auto broken = path_from_utf8("private-marker\xFF");
        Assert::IsTrue(broken.error_if() && broken.error_if()->code == ErrorCode::IoFailure);
        Assert::IsTrue(broken.error_if()->message.find("private-marker") == std::string::npos);
    }

    TEST_METHOD(ProcessLaunchAndCancellationAreDistinctFailures)
    {
        Workspace workspace;
        const auto missing = workspace.root / "missing";
        const auto launch = run_process({missing, {}, {}});
        Assert::IsTrue(launch.error_if() && launch.error_if()->code == ErrorCode::DependencyFailure);
        const ProcessContext cancelled{.cancelled = [] { return true; }};
        const auto stopped = run_process({missing, {}, cancelled});
        Assert::IsTrue(stopped.error_if() && stopped.error_if()->code == ErrorCode::Cancelled);
        Assert::IsTrue(stopped.error_if()->message == "Run cancelled");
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
