#include "artifact_fixture.hpp"
#include "darkhephy/application/publication_planning.hpp"
#include "darkhephy/application/publication_policy.hpp"
#include "darkhephy/application/secret_access.hpp"
#include <CppUnitTest.h>
#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <future>
#include <stdexcept>
#include <thread>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
fs::path environment_path(const wchar_t *name)
{
    std::wstring value(32768, L'\0');
    const auto length = GetEnvironmentVariableW(name, value.data(), static_cast<DWORD>(value.size()));
    Assert::IsTrue(length < value.size(), L"Qualification environment path is too long");
    value.resize(length);
    return fs::path(value);
}

TEST_CLASS(ArtifactStoreTests)
{
  public:
    TEST_METHOD(PublishesVerifiedFixtureToTheBoundBranchAndBuildDirectory)
    {
        Fixture fixture;
        const auto definition = fixture.root / "Build.dh";
        const auto file =
            dh::parse(R"(format 2
parameter branch { type = string default = "local" }
parameter build_number { type = integer default = 1 }
engine studio { project = "Game" scenes = { harbor = "/Game/Maps/Harbor" } }
store qa { provider = directory path = "artifacts/${branch}/${build_number}" }
let verify = true
pipeline drop { package { scenes = [@harbor] strict = $verify } publish { to = @qa } }
)",
                      definition, {.explicit_values = {{"branch", "preview"}, {"build_number", "42"}}});
        constexpr dh::Capability capabilities[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage};
        const dh::EngineAdapter adapters[]{{"studio", capabilities}};
        const auto plan = dh::plan(file, "drop", adapters, dh::HostTarget::Windows);
        const auto &publication = *plan.steps().back().publish;
        Assert::IsTrue(publication.path == "artifacts/preview/42");
        Assert::AreEqual(size_t{1}, publication.package_step);

        dh::production::OperatorProfile profile(nullptr);
        const auto destinations =
            dh::production::publication_destinations(definition, file, profile, &plan, true);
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
        const auto receipt = artifact::publish_verified(provider, publication.request, product);
        Assert::IsTrue(drop_directory(receipt).parent_path() == path);
        Assert::IsTrue(artifact::measure(drop_directory(receipt) / "files/game/artifact.pak") ==
                       fixture.product.manifest.files.begin()->second);
    }

    TEST_METHOD(ResolvesOnlyStoresReferencedByTheSelectedWorkflow)
    {
        Fixture fixture;
        const auto file = dh::parse(R"(format 1
engine studio { project = "Game" scenes = { harbor = "/Game/Maps/Harbor" } }
store qa { provider = "directory" path = "drops/qa" }
store mirror { provider = "directory" path = "drops/qa/mirror" }
pipeline drop {
    package { scenes = ["harbor"] strict = true }
    publish { to = "qa" }
    publish { to = "qa" }
}
pipeline both {
    package { scenes = ["harbor"] strict = true }
    publish { to = "qa" }
    publish { to = "mirror" }
}
)");
        constexpr dh::Capability capabilities[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage};
        const dh::EngineAdapter adapters[]{{"studio", capabilities}};
        const auto selected = dh::plan(file, "drop", adapters, dh::HostTarget::Windows);
        const auto both = dh::plan(file, "both", adapters, dh::HostTarget::Windows);
        const auto profile = fixture.root / "profile.json";
        const auto path_bytes = profile.generic_u8string();
        const std::string profile_path(path_bytes.begin(), path_bytes.end());
        const auto root_bytes = fixture.root.generic_u8string();
        const auto grant =
            "{\"allowedRoot\":" + artifact::json_string(std::string(root_bytes.begin(), root_bytes.end())) +
            "}";
        const auto set_profile = [&](std::string_view effects, bool include_mirror) {
            auto stores = "\"qa\":" + grant;
            if (include_mirror)
            {
                stores += ",\"mirror\":" + grant;
            }

            write(profile,
                  "{\"schema\":1,\"effects\":[" + std::string(effects) + "],\"stores\":{" + stores + "}}");
        };
        const auto resolve = [&](const dh::ResolvedPlan *plan, bool running = false) {
            dh::production::OperatorProfile operator_profile(profile_path.c_str());
            return dh::production::publication_destinations(fixture.root / "Build.dh", file, operator_profile,
                                                            plan, running);
        };

        set_profile(R"("read","write_scratch","publish")", false);
        const auto destinations = resolve(&selected);
        Assert::AreEqual(size_t{1}, destinations.directories.size());
        const auto expected = fs::canonical(fixture.root) / "drops" / "qa";
        Assert::AreEqual(expected.c_str(), destinations.directories.at("qa").c_str());
        Assert::IsTrue(resolve(&selected, true) == destinations);
        Assert::ExpectException<std::invalid_argument>([&] { resolve(&both, true); });

        set_profile(R"("read","publish")", false);
        Assert::IsTrue(resolve(&selected) == destinations);
        Assert::ExpectException<std::invalid_argument>([&] { resolve(&selected, true); });

        set_profile(R"("read","write_scratch","publish")", true);
        Assert::IsTrue(resolve(&selected) == destinations);
        Assert::ExpectException<std::invalid_argument>([&] { resolve(&both); });
        Assert::ExpectException<std::invalid_argument>([&] { resolve(nullptr); });
        Assert::IsFalse(fs::exists(fixture.root / "drops"));
    }

    TEST_METHOD(PlansExplicitArchivePublication)
    {
        const auto file = dh::parse(R"(format 2
engine studio { project = "Game" scenes = { harbor = "/Game/Maps/Harbor" } }
store qa { provider = directory path = "drops" transfer = copy latest = true }
pipeline drop {
    package { scenes = [@harbor] strict = true archive = zip }
    publish { to = @qa archive = zip }
}
)");
        constexpr dh::Capability capabilities[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage};
        const dh::EngineAdapter adapters[]{{"studio", capabilities}};
        const auto selected = dh::plan(file, "drop", adapters, dh::HostTarget::Windows);
        Assert::AreEqual(size_t{1}, selected.steps().back().publish->package_step);
    }

    TEST_METHOD(HttpMetadataKeepsPublicTypesAndUsesTheVerifiedBuild)
    {
        const auto file = dh::parse(R"(format 2
engine unreal { project = "Harbor.uproject" }
parameter build_number { type = integer default = 42 }
store studio { provider = http endpoint = "https://studio.example/drops" method = post file_field = "asset"
               body = { name = "Harbor \"夜\"" build = $build_number ready = true
                        project = $project platform = $platform configuration = $configuration } }
pipeline build_only { build }
)");
        const auto &body = file.stores.at("studio").http->body;
        auto manifest = test_manifest({});
        const auto development = dh::production::http_metadata(body, manifest);
        Assert::IsTrue(development == R"({"build":42,"configuration":"Development","name":"Harbor \"夜\"",)"
                                      R"("platform":"Win64","project":"Harbor","ready":true})");
        manifest.origin.build->configuration = dh::build::BuildConfiguration::Shipping;
        Assert::IsTrue(dh::production::http_metadata(body, manifest).find("\"configuration\":\"Shipping\"") !=
                       std::string::npos);
    }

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
        manifest.files.emplace("game/large.pak", artifact::measure(fixture.stage / "game/large.pak"));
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
                artifact::ContentQualification{artifact::sha256("QA"), 2, 1};
        }

        const auto product =
            artifact::testing::ProductFixture::verified(manifest, fixture.stage, false, qa_report);
        const auto exported = artifact::export_zip(product, fixture.root / "exports");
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
            {options, root, R"({"project":"Harbor \"夜\"","build":42,"release":true})", idempotency},
            exported, [](const auto &use) { use(L"fake-test-secret"); }, true);
        if (scenario == "tamper")
        {
            write(exported.path, "changed");
        }

        const auto publish = [&] { return artifact::publish_verified(provider, request, product); };
        if (scenario == "raw" || scenario == "multipart" || scenario == "json" || idempotency)
        {
            const auto first = publish();
            Assert::IsTrue(first.location.key == publish().location.key);
            Assert::IsTrue(fs::is_regular_file(dh::from_utf8(first.location.reference)));
            if (scenario == "policy")
            {
                manifest.strict_game->content_policy =
                    artifact::ContentQualification{artifact::sha256("release"), 0, 0};
                const auto release_report = fixture.root / "release.json";
                write(release_report, "release");
                const auto release = artifact::testing::ProductFixture::verified(manifest, fixture.stage,
                                                                                 false, release_report);
                Assert::ExpectException<std::invalid_argument>(
                    [&] { artifact::publish_verified(provider, request, release); });
                const auto release_zip = artifact::export_zip(release, fixture.root / "release");
                artifact::HttpProvider other(
                    {options, root, R"({"project":"Harbor \"夜\"","build":42,"release":true})", idempotency},
                    release_zip, [](const auto &use) { use(L"fake-test-secret"); }, true);
                const auto second = artifact::publish_verified(other, request, release);
                Assert::IsTrue(first.location.key != second.location.key);
                Assert::IsTrue(second.location.key ==
                               artifact::publish_verified(other, request, release).location.key);
                write(release_zip.path, "changed");
                Assert::ExpectException<std::runtime_error>(
                    [&] { artifact::publish_verified(other, request, release); });
            }
        }
        else
        {
            Assert::ExpectException<std::runtime_error>(publish);
            Assert::ExpectException<std::runtime_error>(publish);
        }
    }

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
        const auto file = dh::parse(source);
        constexpr dh::Capability capabilities[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage};
        const dh::EngineAdapter adapters[]{{"unreal", capabilities}};
        const auto plan = dh::plan(file, "drop", adapters, dh::HostTarget::Windows);
        const auto &effect = *plan.steps().back().publish;
        const auto &request = effect.request;
        dh::production::OperatorProfile profile(std::getenv(dh::production::profile_environment));
        const auto authorized =
            dh::production::publication_destinations(definition, file, profile, &plan, true);
        const auto root = dh::from_utf8(profile.get()->allowed_roots.at(request.store));
        Fixture fixture;
        auto manifest = fixture.product.manifest;
        manifest.logical_name = request.logical_name;
        const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        const auto exported = artifact::export_zip(product, fixture.root / "exports");
        const auto network_logon =
            dh::production::logon_smb(profile, definition, "drop", 2, *effect.credential, {});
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
        const auto destination = artifact::resolve_destination(definition.parent_path(), root,
                                                               file.stores.at(request.store).path.value);
        Assert::IsTrue(artifact::contains_path(authorized.directories.at(request.store), destination));
        artifact::DirectoryProvider provider(destination, &exported);
        const auto receipt = artifact::publish_verified(provider, request, product);
        const auto archive_path = drop_directory(receipt) / exported.path.filename();
        Assert::IsTrue(artifact::measure(archive_path) == exported.archive);
        Assert::IsTrue(fs::exists(destination / "latest.json"));
        Assert::IsTrue(artifact::publish_verified(provider, request, product).location.key ==
                       receipt.location.key);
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
        const auto manifest = test_manifest({{"artifact.pak", artifact::measure(file)}});
        const auto product = artifact::testing::ProductFixture::verified(manifest, stage);
        const auto archive = artifact::export_zip(product, work / "exports");
        const artifact::PublicationRequest request{
            "qa",
            manifest.product,
            *manifest.origin.build,
            {},
            artifact::ArchivePublication{artifact::DirectoryTransfer::Copy, true}};
        artifact::DirectoryProvider provider(work / "store", &archive);
        const bool interrupt = !fs::exists(work / "retry");
        unsigned checkpoints = 0;
        artifact::publish_verified(provider, request, product, [&] {
            if (interrupt && ++checkpoints == 2)
            {
                std::_Exit(82);
            }
        });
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
        const auto store = artifact::resolve_destination(root, root, "qa");
        const auto stage = control.parent_path() / "stage";
        Assert::IsTrue(fs::is_regular_file(stage / "artifact.pak"),
                       L"Blocked: directory worker stage is missing artifact.pak.");
        const Fixture::StagedFixture product{
            test_manifest({{"artifact.pak", artifact::measure(stage / "artifact.pak")}}), stage};
        write(control / "pid", std::to_string(GetCurrentProcessId()));
        unsigned calls = 0;
        const auto receipt = publish_directory(store, "qa", product, [&] {
            ++calls;
            if (mode == L"contender")
            {
                if (fs::is_directory(control / "release"))
                {
                    throw std::runtime_error("Qualification observer stopped the contender");
                }

                if (calls == 2)
                {
                    fs::create_directory(control / "ready");
                }

                return;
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
                return;
            }

            fs::create_directory(control / "ready");
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(90);
            while (!fs::is_directory(control / "release"))
            {
                if (std::chrono::steady_clock::now() >= deadline)
                {
                    throw std::runtime_error("Timed out waiting for the qualification observer");
                }

                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }

            if (mode == L"interrupt")
            {
                // Exit only this disposable test host without unwinding the publish call.
                std::_Exit(81);
            }
        });
        write(control / "key", receipt.location.key);
    }
};
TEST_CLASS(WorkflowPublicationTests)
{
  public:
    TEST_METHOD(UgsBundleBindsTheWindowsDevelopmentEditorBuild)
    {
        const auto file = dh::parse(R"(format 2
engine unreal { project = "HarborGame/HarborGame.uproject" }
pipeline artists { build { role = editor configuration = development } editor_bundle { format = ugs } }
)");
        constexpr dh::Capability capabilities[]{dh::Capability::Compilation, dh::Capability::EditorBuild};
        const dh::EngineAdapter adapter{"unreal", capabilities};
        const dh::PlanningOptions options{.qualify_build =
                                              [](const auto &spec, const auto &) {
                                                  return spec.role == dh::build::BuildRole::Editor
                                                             ? "HarborEditor"
                                                             : "HarborGame";
                                              },
                                          .inspect_editor_source = [] { return dh::EditorSourceStamp{8, 6}; },
                                          .policy = dh::production::planning::policy};
        const auto plan = dh::plan(file, "artists", std::span(&adapter, 1), dh::HostTarget::Windows, options);
        const auto &bundle = plan.steps()[1].editor_bundle.value();
        Assert::AreEqual(size_t{1}, bundle.build_step);
        Assert::IsTrue(bundle.name == "HarborGame-Editor" && bundle.game_target == "HarborGame");
        Assert::IsTrue(plan.steps().front().build->editor_code_changelist == 6);
        dh::validate_bindings(file, dh::HostTarget::Windows, dh::production::planning::policy);

        auto wrong = file;
        wrong.pipelines.at("artists").steps.front().build.role->value = dh::build::BuildRole::Game;
        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::validate_bindings(wrong, dh::HostTarget::Windows, dh::production::planning::policy); });
        wrong.pipelines.at("artists").steps.erase(wrong.pipelines.at("artists").steps.begin());
        Assert::ExpectException<std::invalid_argument>(
            [&] { dh::validate_bindings(wrong, dh::HostTarget::Windows, dh::production::planning::policy); });
    }

    TEST_METHOD(HttpPublicationBindsEachArchiveProducer)
    {
        const auto definition = dh::parse(R"(format 2
engine studio { project = "Harbor.uproject" scenes = { harbor = "/Game/Maps/Harbor" } }
store studio_api { provider = http endpoint = "https://studio.example/upload" method = put }
pipeline drops {
    package { name = "first" scenes = [@harbor] strict = true archive = zip }
    publish { to = @studio_api archive = zip }
    package { scenes = [@harbor] strict = true configuration = shipping archive = zip }
    publish { to = @studio_api archive = zip }
}
)");
        constexpr dh::Capability capabilities[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage};
        const dh::EngineAdapter adapter{"studio", capabilities};
        const dh::PlanningOptions options{
            .qualify_build = [](const auto &, const auto &) { return "Harbor"; },
            .policy = dh::production::planning::policy};
        const auto plan =
            dh::plan(definition, "drops", std::span(&adapter, 1), dh::HostTarget::Windows, options);
        const auto &first = *plan.steps()[1].publish;
        const auto &second = *plan.steps()[3].publish;
        Assert::IsTrue(first.request.store == "studio_api" && second.request.store == "studio_api");
        Assert::IsTrue(first.package_step == 1 && second.package_step == 3);
        Assert::IsTrue(first.request.logical_name == "first");
        Assert::IsTrue(first.request.planned_build.configuration ==
                       dh::build::BuildConfiguration::Development);
        Assert::IsTrue(second.request.planned_build.configuration == dh::build::BuildConfiguration::Shipping);
        Assert::IsTrue(first.request.archive && second.request.archive);
    }
};

} // namespace tests
