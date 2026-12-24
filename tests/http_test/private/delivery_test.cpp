#include <CppUnitTest.h>
#include <fstream>
#include <http/provider.hpp>
#include <test_support/artifacts_test/archive_fixture.hpp>
#include <test_support/result_test/assertions.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
namespace
{
auto publish_fixture(artifact::HttpProvider &provider, const artifact::PublicationRequest &request,
                     const artifact::VerifiedProduct &product)
{
    return artifact::publish_verified(provider, request, product);
}
} // namespace

TEST_CLASS(HttpDeliveryTests)
{
  public:
    TEST_METHOD(HttpPublicationFixture)
    {
        const auto endpoint = dh::path_utf8(environment_path(L"DARKHEPHY_TEST_HTTP_ENDPOINT"));
        if (endpoint.empty())
        {
            Assert::Fail(
                L"[DarkHephy qualification skipped] Configure the HTTP endpoint to run this fixture.");
        }

        const auto root = environment_path(L"DARKHEPHY_TEST_HTTP_RECEIPTS");
        Assert::IsTrue(root.is_absolute(),
                       L"Blocked: DARKHEPHY_TEST_HTTP_RECEIPTS must name an absolute directory path.");
        const auto scenario = dh::path_utf8(environment_path(L"DARKHEPHY_TEST_HTTP_SCENARIO"));
        Fixture fixture;
        write(fixture.stage / "game/large.pak", std::string(3 * 1024 * 1024 + 2, '\x9a'));
        auto manifest = fixture.product.manifest;
        manifest.files.emplace(
            "game/large.pak", dh::testing::expect_value(artifact::measure(fixture.stage / "game/large.pak")));
        if (scenario != "raw")
        {
            manifest.logical_name = "Harbor-Custom";
        }

        fs::path qa_report;
        if (scenario == "policy")
        {
            qa_report = fixture.root / "qa.json";
            write(qa_report, "QA");
            manifest.strict_game->content_policy =
                artifact::ContentQualification{dh::testing::expect_value(artifact::sha256("QA")), 2, 1};
        }

        const auto product =
            artifact::testing::ProductFixture::verified(manifest, fixture.stage, false, qa_report);
        const auto exported =
            dh::testing::expect_value(artifact::export_zip(product, fixture.root / "exports"));
        artifact::HttpOptions options;
        options.endpoint = endpoint;
        options.method = scenario == "raw" ? artifact::HttpMethod::Put : artifact::HttpMethod::Post;
        options.headers.emplace("x-studio-test", "fixture");
        options.digest_header = "X-Verified-Sha";
        options.size_header = "X-Verified-Size";
        if (scenario != "raw")
        {
            options.file_field = "asset";
            options.metadata_field = "build_data";
        }

        options.json = scenario == "json";
        const bool idempotency = scenario == "retry" || scenario == "interrupt-retry" || scenario == "policy";
        const artifact::PublicationRequest request{"studio", manifest.product, *manifest.origin.build,
                                                   manifest.logical_name, artifact::ArchivePublication{}};
        artifact::HttpProvider provider(
            {options, root, R"({"project":"Harbor \"å¤œ\"","build":42,"release":true})", idempotency},
            exported, [](const auto &use) { return use(L"fake-test-secret"); }, true);
        if (scenario == "tamper")
        {
            write(exported.path, "changed");
        }

        const auto publish = [&] { return publish_fixture(provider, request, product); };
        if (scenario == "raw" || scenario == "multipart" || scenario == "json" || idempotency)
        {
            const auto first = dh::testing::expect_value(publish());
            Assert::IsTrue(first.location.key == dh::testing::expect_value(publish()).location.key);
            Assert::IsTrue(fs::is_regular_file(dh::from_utf8(first.location.reference)));
            if (scenario == "policy")
            {
                manifest.strict_game->content_policy = artifact::ContentQualification{
                    dh::testing::expect_value(artifact::sha256("release")), 0, 0};
                const auto release_report = fixture.root / "release.json";
                write(release_report, "release");
                const auto release = artifact::testing::ProductFixture::verified(manifest, fixture.stage,
                                                                                 false, release_report);
                dh::testing::expect_failure(artifact::publish_verified(provider, request, release));
                const auto release_zip =
                    dh::testing::expect_value(artifact::export_zip(release, fixture.root / "release"));
                artifact::HttpProvider other(
                    {options, root, R"({"project":"Harbor \"å¤œ\"","build":42,"release":true})", idempotency},
                    release_zip, [](const auto &use) { return use(L"fake-test-secret"); }, true);
                const auto second =
                    dh::testing::expect_value(artifact::publish_verified(other, request, release));
                Assert::IsTrue(first.location.key != second.location.key);
                Assert::IsTrue(second.location.key ==
                               dh::testing::expect_value(artifact::publish_verified(other, request, release))
                                   .location.key);
                write(release_zip.path, "changed");
                dh::testing::expect_operation_failure(artifact::publish_verified(other, request, release));
            }
        }
        else
        {
            dh::testing::expect_operation_failure(publish());
            dh::testing::expect_operation_failure(publish());
        }
    }
};
} // namespace tests
