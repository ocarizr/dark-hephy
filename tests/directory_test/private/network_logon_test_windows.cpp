#include "publication_fixture.hpp"
#include <CppUnitTest.h>
#include <Windows.h>
#include <algorithm>
#include <application/publication_planning.hpp>
#include <application/publication_policy.hpp>
#include <application/secret_access.hpp>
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
TEST_CLASS(DirectoryLogonTests)
{
  public:
    TEST_METHOD(QualifiesExplicitSmbCredential)
    {
        const auto definition = environment_path(L"DARKHEPHY_TEST_SMB_DEFINITION");
        if (definition.empty())
        {
            Assert::Fail(
                L"[DarkHephy qualification skipped] Configure the SMB definition to run this fixture.");
        }

        std::ifstream definition_file(definition, std::ios::binary);
        const std::string source{std::istreambuf_iterator<char>(definition_file), {}};
        const auto file = dh::testing::expect_value(dh::parse(source));
        constexpr dh::Capability capabilities[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage};
        const dh::EngineAdapter adapters[]{{"unreal", capabilities}};
        const auto plan =
            dh::testing::expect_value(dh::plan(file, "drop", adapters, dh::HostTarget::Windows));
        const auto &effect = *plan.steps().back().publish;
        const auto &request = effect.request;
        dh::production::OperatorProfile profile(std::getenv(dh::production::profile_environment));
        const auto authorized = dh::testing::expect_value(
            dh::production::publication_destinations(definition, file, profile, &plan, true));
        const auto root =
            dh::from_utf8(dh::testing::expect_value(profile.get())->allowed_roots.at(request.store));
        Fixture fixture;
        auto manifest = fixture.product.manifest;
        manifest.logical_name = request.logical_name;
        const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        const auto exported =
            dh::testing::expect_value(artifact::export_zip(product, fixture.root / "exports"));
        const auto network_logon = dh::testing::expect_value(
            dh::production::logon_smb(profile, definition, "drop", 2, *effect.credential, {}));
        HANDLE thread_token = nullptr;
        Assert::IsTrue(OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &thread_token));
        TOKEN_STATISTICS thread_stats{};
        DWORD size = 0;
        const auto queried =
            GetTokenInformation(thread_token, TokenStatistics, &thread_stats, sizeof(thread_stats), &size);
        CloseHandle(thread_token);
        Assert::IsTrue(queried);
        HANDLE process_token = nullptr;
        Assert::IsTrue(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &process_token));
        TOKEN_STATISTICS process_stats{};
        const auto process_queried =
            GetTokenInformation(process_token, TokenStatistics, &process_stats, sizeof(process_stats), &size);
        CloseHandle(process_token);
        Assert::IsTrue(process_queried);
        Assert::IsTrue(thread_stats.AuthenticationId.LowPart != process_stats.AuthenticationId.LowPart ||
                       thread_stats.AuthenticationId.HighPart != process_stats.AuthenticationId.HighPart);
        const auto destination = dh::testing::expect_value(artifact::resolve_destination(
            definition.parent_path(), root, file.stores.at(request.store).path.value));
        Assert::IsTrue(artifact::contains_path(authorized.directories.at(request.store), destination));
        artifact::DirectoryProvider provider(destination, &exported);
        const auto receipt =
            dh::testing::expect_value(artifact::publish_verified(provider, request, product));
        const auto archive_path = drop_directory(receipt) / exported.path.filename();
        Assert::IsTrue(dh::testing::expect_value(artifact::measure(archive_path)) == exported.archive);
        Assert::IsTrue(fs::exists(destination / "latest.json"));
        Assert::IsTrue(
            dh::testing::expect_value(artifact::publish_verified(provider, request, product)).location.key ==
            receipt.location.key);
    }
};
} // namespace tests
