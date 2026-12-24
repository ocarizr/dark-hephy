#include "publication_fixture.hpp"
#include <CppUnitTest.h>
#include <Windows.h>
#include <algorithm>
#include <application/publication_planning.hpp>
#include <application/publication_policy.hpp>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <future>
#include <stdexcept>
#include <test_support/result_test/assertions.hpp>
#include <thread>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
TEST_CLASS(DirectoryWorkerTests)
{
  public:
    TEST_METHOD(PublishesVerifiedFixtureToTheBoundBranchAndBuildDirectory)
    {
        Fixture fixture;
        const auto definition = fixture.root / "Build.dh";
        const auto file = dh::testing::expect_value(
            dh::parse(R"(format 2
parameter branch { type = string default = "local" }
parameter build_number { type = integer default = 1 }
engine studio { project = "Game" scenes = { harbor = "/Game/Maps/Harbor" } }
store qa { provider = directory path = "artifacts/${branch}/${build_number}" }
let verify = true
pipeline drop { package { scenes = [@harbor] strict = $verify } publish { to = @qa } }
)",
                      definition, {.explicit_values = {{"branch", "preview"}, {"build_number", "42"}}}));
        constexpr dh::Capability capabilities[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage};
        const dh::EngineAdapter adapters[]{{"studio", capabilities}};
        const auto plan =
            dh::testing::expect_value(dh::plan(file, "drop", adapters, dh::HostTarget::Windows));
        const auto &publication = *plan.steps().back().publish;
        Assert::IsTrue(publication.path == "artifacts/preview/42");
        Assert::AreEqual(size_t{1}, publication.package_step);

        dh::production::OperatorProfile profile(nullptr);
        const auto destinations = dh::testing::expect_value(
            dh::production::publication_destinations(definition, file, profile, &plan, true));
        const auto &path = destinations.directories.at(publication.request.store);
        Assert::IsTrue(path == fs::canonical(fixture.root) / "artifacts" / "preview" / "42");
        Assert::IsFalse(fs::exists(path));
        fixture.product.manifest.origin.build = publication.request.planned_build;
        fixture.product.manifest.origin.build->target = "Harbor";
        fixture.product.manifest.origin.build->engine_build = "1";
        Assert::IsTrue(fixture.product.manifest.origin.build->matches(publication.request.planned_build));
        artifact::DirectoryProvider provider(path);
        const auto product =
            artifact::testing::ProductFixture::verified(fixture.product.manifest, fixture.stage);
        const auto receipt =
            dh::testing::expect_value(artifact::publish_verified(provider, publication.request, product));
        Assert::IsTrue(drop_directory(receipt).parent_path() == path);
        Assert::IsTrue(dh::testing::expect_value(
                           artifact::measure(drop_directory(receipt) / "files/game/artifact.pak")) ==
                       fixture.product.manifest.files.begin()->second);
    }

    TEST_METHOD(ArchiveInterruptionWorker)
    {
        const auto work = environment_path(L"DARKHEPHY_TEST_ARCHIVE_INTERRUPTION");
        if (work.empty())
        {
            Assert::Fail(L"[DarkHephy qualification skipped] Run through the Python archive interruption "
                         L"qualification.");
        }

        const auto stage = work / "stage";
        const auto file = stage / "artifact.pak";
        Assert::IsTrue(fs::is_regular_file(file),
                       L"Blocked: archive interruption fixture is missing artifact.pak.");
        const auto manifest =
            test_manifest({{"artifact.pak", dh::testing::expect_value(artifact::measure(file))}});
        const auto product = artifact::testing::ProductFixture::verified(manifest, stage);
        const auto archive = dh::testing::expect_value(artifact::export_zip(product, work / "exports"));
        const artifact::PublicationRequest request{
            "qa",
            manifest.product,
            *manifest.origin.build,
            {},
            artifact::ArchivePublication{artifact::DirectoryTransfer::Copy, true}};
        artifact::DirectoryProvider provider(work / "store", &archive);
        const bool interrupt = !fs::exists(work / "retry");
        unsigned checkpoints = 0;
        dh::testing::expect_value(artifact::publish_verified(provider, request, product, [&] {
            if (interrupt && ++checkpoints == 2)
            {
                std::_Exit(82);
            }

            return dh::Result<void>::success();
        }));
    }

    TEST_METHOD(QualificationPublisherWorker)
    {
        const fs::path control = environment_path(L"DARKHEPHY_TEST_PUBLISH_WORKER");
        if (control.empty())
        {
            if (!environment_path(L"DARKHEPHY_TEST_PUBLISH_ROOT").empty())
            {
                Assert::Fail(L"Blocked: Run through the Python directory store qualification.");
            }

            Assert::Fail(
                L"[DarkHephy qualification skipped] Run through the Python directory store qualification.");
        }

        Assert::IsTrue(control.is_absolute() && fs::is_directory(control),
                       L"Blocked: directory worker control must name an existing directory.");
        const auto mode = control.filename();
        Assert::IsTrue(mode == L"interrupt" || mode == L"retry" || mode == L"contender");
        const auto root = environment_path(L"DARKHEPHY_TEST_PUBLISH_ROOT");
        Assert::IsTrue(root.is_absolute() && fs::is_directory(root),
                       L"Blocked: DARKHEPHY_TEST_PUBLISH_ROOT must name an existing directory.");
        const auto store = dh::testing::expect_value(artifact::resolve_destination(root, root, "qa"));
        const auto stage = control.parent_path() / "stage";
        Assert::IsTrue(fs::is_regular_file(stage / "artifact.pak"),
                       L"Blocked: directory worker stage is missing artifact.pak.");
        const Fixture::StagedFixture product{
            test_manifest(
                {{"artifact.pak", dh::testing::expect_value(artifact::measure(stage / "artifact.pak"))}}),
            stage};
        write(control / "pid", std::to_string(GetCurrentProcessId()));
        unsigned calls = 0;
        const auto receipt =
            dh::testing::expect_value(publish_directory(store, "qa", product, [&]() -> dh::Result<void> {
                ++calls;
                if (mode == L"contender")
                {
                    if (fs::is_directory(control / "release"))
                    {
                        return dh::Result<void>::failure(
                            {dh::ErrorCode::Cancelled, "Qualification observer stopped the contender"});
                    }

                    if (calls == 2)
                    {
                        fs::create_directory(control / "ready");
                    }

                    return dh::Result<void>::success();
                }

                bool pause = mode == L"interrupt" && calls == 2;
                if (mode == L"retry")
                {
                    for (const auto &entry : fs::directory_iterator(store / ".darkhephy-staging-v1"))
                    {
                        if (entry.is_directory() &&
                            fs::is_regular_file(entry.path() / artifact::receipt_filename))
                        {
                            pause = true;
                        }
                    }
                }

                if (!pause)
                {
                    return dh::Result<void>::success();
                }

                fs::create_directory(control / "ready");
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(90);
                while (!fs::is_directory(control / "release"))
                {
                    if (std::chrono::steady_clock::now() >= deadline)
                    {
                        return dh::Result<void>::failure(
                            {dh::ErrorCode::Unavailable, "Timed out waiting for the qualification observer"});
                    }

                    std::this_thread::sleep_for(std::chrono::milliseconds(20));
                }

                if (mode == L"interrupt")
                {
                    // Exit only this disposable test host without unwinding the publish call.
                    std::_Exit(81);
                }

                return dh::Result<void>::success();
            }));
        write(control / "key", receipt.location.key);
    }
};
} // namespace tests
