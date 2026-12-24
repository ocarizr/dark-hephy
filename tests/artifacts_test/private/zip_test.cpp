#include <CppUnitTest.h>
#include <future>
#include <result/throwing_boundary.hpp>
#include <test_support/artifacts_test/archive_fixture.hpp>
#include <thread>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
TEST_CLASS(ArtifactZipTests)
{
  public:
    TEST_METHOD(ExportsStoredZipWithExactInventoryAndStableIdentity)
    {
        Fixture fixture;
        const std::string unicode = "game/\xc3\xa9/empty";
        const auto empty = fixture.stage / dh::from_utf8(unicode);
        fs::create_directories(empty.parent_path());
        write(empty, "");
        auto &manifest = fixture.product.manifest;
        manifest.files.emplace(unicode, dh::legacy::value_or_throw(artifact::measure(empty)));
        const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);

        auto output = environment_path(L"DARKHEPHY_TEST_ZIP_OUTPUT");
        if (output.empty())
        {
            output = fixture.root / "exports";
        }

        const auto first = dh::legacy::value_or_throw(artifact::export_zip(product, output));
        Assert::IsTrue(first.path.filename() == "Harbor-Win64-Development.zip");
        Assert::IsTrue(fs::equivalent(first.path.parent_path(), output),
                       L"The export belongs to the requested directory.");
        Assert::IsTrue(first.archive == dh::legacy::value_or_throw(artifact::measure(first.path)));
        Assert::IsTrue(first.content == dh::legacy::value_or_throw(artifact::content_identity(manifest)));
        Assert::IsTrue(first.archive ==
                       dh::legacy::value_or_throw(artifact::verify_zip(first.path, manifest.files)));
        Assert::ExpectException<std::runtime_error>(
            [&] { dh::legacy::value_or_throw(artifact::export_zip(product, output)); });

        manifest.logical_name = "Custom name";
        const auto named = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        const auto second = dh::legacy::value_or_throw(artifact::export_zip(named, fixture.root / "repeat"));
        Assert::IsTrue(second.path.filename() == "Custom name.zip");
        Assert::IsTrue(first.archive == second.archive);
        Assert::IsTrue(first.content == second.content);
    }

    TEST_METHOD(ExportsZip64AtTheFileSizeAndOffsetSentinels)
    {
        const auto output = environment_path(L"DARKHEPHY_TEST_ZIP64_SIZE_OUTPUT");
        if (output.empty())
        {
            if (std::getenv("DARKHEPHY_QUALIFY_ZIP64"))
            {
                Assert::Fail(L"Blocked: Set DARKHEPHY_TEST_ZIP64_SIZE_OUTPUT for the 4 GiB ZIP64 case.");
            }

            Assert::Fail(L"[DarkHephy qualification skipped] Set DARKHEPHY_TEST_ZIP64_SIZE_OUTPUT for the 4 "
                         L"GiB ZIP64 case.");
        }

        Assert::IsTrue(output.is_absolute() && (!fs::exists(output) || fs::is_directory(output)),
                       L"Blocked: ZIP64 output must be an absolute directory path.");

        Fixture fixture;
        auto &manifest = fixture.product.manifest;
        const auto large = fixture.stage / "boundary.bin";
        constexpr auto size = std::uint64_t{UINT32_MAX};
        write(large, "start");
        fs::resize_file(large, size);
        const auto evidence = dh::legacy::value_or_throw(artifact::measure(large));
        Assert::AreEqual(size, evidence.bytes);
        manifest.files.emplace("boundary.bin", evidence);
        const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        const auto archive = dh::legacy::value_or_throw(artifact::export_zip(product, output));
        Assert::IsTrue(archive.archive.bytes > size);
    }

    TEST_METHOD(ExportsZip64AtTheEntryCountSentinel)
    {
        const auto output = environment_path(L"DARKHEPHY_TEST_ZIP64_COUNT_OUTPUT");
        if (output.empty())
        {
            if (std::getenv("DARKHEPHY_QUALIFY_ZIP64"))
            {
                Assert::Fail(
                    L"Blocked: Set DARKHEPHY_TEST_ZIP64_COUNT_OUTPUT for the 65,535-entry ZIP64 case.");
            }

            Assert::Fail(L"[DarkHephy qualification skipped] Set DARKHEPHY_TEST_ZIP64_COUNT_OUTPUT for the "
                         L"65,535-entry ZIP64 case.");
        }

        Assert::IsTrue(output.is_absolute() && (!fs::exists(output) || fs::is_directory(output)),
                       L"Blocked: ZIP64 output must be an absolute directory path.");

        Fixture fixture;
        auto &manifest = fixture.product.manifest;
        constexpr unsigned zip64_count = UINT16_MAX;
        const artifact::FileEvidence empty{0, dh::legacy::value_or_throw(artifact::sha256(""))};
        for (unsigned index = 1; index < zip64_count; ++index)
        {
            const auto name = "game/" + std::to_string(index);
            write(fixture.stage / dh::from_utf8(name), "");
            manifest.files.emplace(name, empty);
        }

        Assert::IsTrue(manifest.files.size() == zip64_count);
        const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        dh::legacy::value_or_throw(artifact::export_zip(product, output));
    }

    TEST_METHOD(ZipCommitPreservesADestinationCreatedWhileWriting)
    {
        Fixture fixture;
        const auto output = fixture.root / "exports";
        const auto destination = output / "Harbor-Win64-Development.zip";
        const auto product =
            artifact::testing::ProductFixture::verified(fixture.product.manifest, fixture.stage);
        bool inserted = false;
        Assert::ExpectException<std::runtime_error>([&] {
            dh::legacy::value_or_throw(artifact::export_zip(product, output, [&] {
                if (!inserted &&
                    std::ranges::any_of(fs::directory_iterator(fixture.root),
                                        [](const auto &entry) { return entry.path().extension() == ".tmp"; }))
                {
                    Assert::IsTrue(fs::is_empty(output));
                    write(destination, "owned by another writer");
                    inserted = true;
                }

                return dh::Result<void>::success();
            }));
        });
        Assert::IsTrue(inserted);
        Assert::IsTrue(dh::legacy::value_or_throw(artifact::measure(destination)).sha256 ==
                       dh::legacy::value_or_throw(artifact::sha256("owned by another writer")));
        Assert::IsTrue(std::distance(fs::directory_iterator(output), fs::directory_iterator()) == 1);
        Assert::IsFalse(std::ranges::any_of(fs::directory_iterator(fixture.root), [](const auto &entry) {
            return entry.path().extension() == ".tmp";
        }));
    }

    TEST_METHOD(RejectsTamperedArchivesAndRejectsFailedExportsWithoutCommitting)
    {
        Fixture fixture;
        auto manifest = fixture.product.manifest;
        const auto output = fixture.root / "exports";
        const auto source = fixture.stage / "game/artifact.pak";
        const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        const auto export_fixture = [&] {
            return dh::legacy::value_or_throw(artifact::export_zip(product, output));
        };

        write(source, "xyz");
        Assert::ExpectException<std::runtime_error>(export_fixture);
        write(source, "abc");
        write(fixture.stage / "extra", "");
        Assert::ExpectException<std::runtime_error>(export_fixture);
        fs::remove(fixture.stage / "extra");
        const auto link = fixture.root / "hard-link";
        fs::create_hard_link(source, link);
        Assert::ExpectException<std::invalid_argument>(export_fixture);
        fs::remove(link);
        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::legacy::value_or_throw(artifact::export_zip(product, fixture.stage / "exports")); });
        unsigned calls = 0;
        const auto interrupted = artifact::export_zip(product, output, [&] {
            if (++calls == 4)
            {
                return dh::Result<void>::failure({dh::ErrorCode::Cancelled, "cancelled"});
            }

            return dh::Result<void>::success();
        });
        Assert::IsTrue(interrupted.error_if() != nullptr);
        Assert::IsTrue(interrupted.error_if()->code == dh::ErrorCode::Cancelled);
        Assert::AreEqual(4u, calls);
        Assert::IsTrue(!fs::exists(output) || fs::is_empty(output));

        for (auto name :
             {"../outside", "GAME/another", "game/ARTIFACT.PAK", "game/artifact.pak/child", "NUL.txt"})
        {
            auto unsafe = manifest;
            unsafe.files.emplace(name, manifest.files.begin()->second);
            const auto bad = artifact::testing::ProductFixture::verified(unsafe, fixture.stage);
            Assert::ExpectException<std::invalid_argument>(
                [&] { dh::legacy::value_or_throw(artifact::export_zip(bad, output)); });
        }

        const auto archive = export_fixture();
        {
            std::fstream bytes(archive.path, std::ios::binary | std::ios::in | std::ios::out);
            bytes.seekp(30 + std::string_view("game/artifact.pak").size());
            bytes.put('z');
        }

        Assert::ExpectException<std::runtime_error>(
            [&] { dh::legacy::value_or_throw(artifact::verify_zip(archive.path, manifest.files)); });
        fs::remove(archive.path);
        const auto retry = export_fixture();
        {
            // The end record still fits, but the central directory signature is corrupt.
            constexpr auto central_offset = 30 + std::string_view("game/artifact.pak").size() + 3;
            std::fstream bytes(retry.path, std::ios::binary | std::ios::in | std::ios::out);
            bytes.seekp(central_offset);
            bytes.put('Z');
        }

        Assert::ExpectException<std::runtime_error>(
            [&] { dh::legacy::value_or_throw(artifact::verify_zip(retry.path, manifest.files)); });
        fs::remove(retry.path);
        const auto complete = export_fixture();
        fs::resize_file(complete.path, complete.archive.bytes - 1);
        Assert::ExpectException<std::runtime_error>(
            [&] { dh::legacy::value_or_throw(artifact::verify_zip(complete.path, manifest.files)); });
    }
};
} // namespace tests
