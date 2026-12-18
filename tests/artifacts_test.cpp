#include "../src/artifacts.hpp"
#include "../src/cli_publication.hpp"
#include "../src/cli_secret.hpp"
#include "../src/paths.hpp"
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

namespace fs = std::filesystem;
namespace artifact = dh::artifacts;

namespace dh::artifacts::testing
{
struct ProductFixture
{
    static VerifiedProduct verified(const Manifest &manifest, const std::filesystem::path &stage,
                                    bool legacy_schema1 = false, const std::filesystem::path &report = {})
    {
        return {manifest, stage, legacy_schema1, report};
    }
};
} // namespace dh::artifacts::testing

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
namespace
{
void write(const fs::path &path, std::string_view bytes)
{
    std::ofstream output(path, std::ios::binary);
    output << bytes;
    output.close();
    if (!output)
    {
        throw std::runtime_error("Cannot write test fixture");
    }
}

artifact::Manifest test_manifest(artifact::FileInventory files)
{
    using namespace dh::build;
    return {artifact::GamePackage{BuildRole::Game},
            {.project = "Harbor.uproject",
             .build = Identity{"unreal", BuildRole::Game, BuildConfiguration::Development,
                               TargetPlatform::Windows, Architecture::X64, "Harbor", "fixture-engine-build"}},
            std::move(files),
            artifact::StrictGameQualification{{"/Game/Maps/Harbor"}, {}}};
}

struct Fixture
{
    fs::path root;
    fs::path stage;
    fs::path store;

    struct StagedFixture
    {
        artifact::Manifest manifest;
        fs::path stage;
        bool legacy_schema1 = false;
        fs::path report{};
    };

    StagedFixture product;

    Fixture()
    {
        static std::atomic<unsigned> next;
        root =
            fs::temp_directory_path() /
            ("dh-artifacts-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
             "-" + std::to_string(++next));
        stage = root / "stage";
        store = root / "store";
        fs::create_directories(stage / "game");
        const auto file = stage / "game/artifact.pak";
        write(file, "abc");
        product = {test_manifest({{"game/artifact.pak", artifact::measure(file)}}), stage};
    }

    ~Fixture()
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
};

fs::path environment_path(const wchar_t *name)
{
    std::wstring value(32768, L'\0');
    const auto length = GetEnvironmentVariableW(name, value.data(), static_cast<DWORD>(value.size()));
    Assert::IsTrue(length < value.size(), L"Qualification environment path is too long");
    value.resize(length);
    return fs::path(value);
}

artifact::Receipt publish_directory(const fs::path &destination, std::string store,
                                    const Fixture::StagedFixture &fixture,
                                    const std::function<void()> &checkpoint = {})
{
    artifact::DirectoryProvider provider(destination);
    const artifact::PublicationRequest request{std::move(store), fixture.manifest.product,
                                               fixture.manifest.origin.build.value(),
                                               fixture.manifest.logical_name};
    const auto product = artifact::testing::ProductFixture::verified(fixture.manifest, fixture.stage,
                                                                     fixture.legacy_schema1, fixture.report);
    return artifact::publish_verified(provider, request, product, checkpoint);
}

fs::path drop_directory(const artifact::Receipt &receipt)
{
    return dh::from_utf8(receipt.location.reference).parent_path().make_preferred();
}

class RecordingProvider final : public artifact::PublicationProvider
{
  public:
    size_t calls = 0;
    std::optional<std::string> name;

  private:
    artifact::PublicationLocation commit(const artifact::PublicationRequest &request,
                                         const artifact::VerifiedProduct &,
                                         const std::function<void()> &) override
    {
        ++calls;
        name = request.logical_name;
        return {"test-key", "test-reference"};
    }
};

size_t complete_drops(const fs::path &store)
{
    size_t drops = 0;
    for (const auto &entry : fs::directory_iterator(store))
    {
        if (fs::is_regular_file(entry.path() / artifact::receipt_filename))
        {
            ++drops;
        }
    }

    return drops;
}
} // namespace

TEST_CLASS(ArtifactStoreTests)
{
  public:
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
            dh::cli::OperatorProfile operator_profile(profile_path.c_str());
            return dh::cli::publication_destinations(fixture.root / "Build.dh", file, operator_profile, plan,
                                                     running);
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
        const auto development = dh::cli::http_metadata(body, manifest);
        Assert::IsTrue(development == R"({"build":42,"configuration":"Development","name":"Harbor \"夜\"",)"
                                      R"("platform":"Win64","project":"Harbor","ready":true})");
        manifest.origin.build->configuration = dh::build::BuildConfiguration::Shipping;
        Assert::IsTrue(dh::cli::http_metadata(body, manifest).find("\"configuration\":\"Shipping\"") !=
                       std::string::npos);
    }

    TEST_METHOD(HttpPublicationFixture)
    {
        const auto endpoint = dh::path_utf8(environment_path(L"DARKHEPHY_TEST_HTTP_ENDPOINT"));
        if (endpoint.empty())
        {
            return;
        }

        const auto root = environment_path(L"DARKHEPHY_TEST_HTTP_RECEIPTS");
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

    TEST_METHOD(PolicyEvidenceDistinguishesEqualBytesAndCannotBeReusedWithAnotherPolicy)
    {
        Fixture fixture;
        auto manifest = fixture.product.manifest;
        manifest.strict_game->content_policy = artifact::ContentQualification{artifact::sha256("QA"), 2, 1};
        const auto qa_report = fixture.root / "qa.json";
        write(qa_report, "QA");
        const auto qa =
            artifact::testing::ProductFixture::verified(manifest, fixture.stage, false, qa_report);
        const auto zip = artifact::export_zip(qa, fixture.root / "qa");
        const artifact::PublicationRequest request{
            "qa",
            manifest.product,
            *manifest.origin.build,
            {},
            artifact::ArchivePublication{artifact::DirectoryTransfer::Copy, true}};
        artifact::DirectoryProvider provider(fixture.store, &zip);
        const auto first = artifact::publish_verified(provider, request, qa);
        Assert::IsTrue(artifact::publish_verified(provider, request, qa).location.key == first.location.key);
        const auto latest = fixture.store / "latest.json";
        const auto qa_latest = artifact::measure(latest);
        const auto receipt = drop_directory(first) / "receipt.json";
        std::ifstream input(receipt);
        const std::string json((std::istreambuf_iterator<char>(input)), {});
        Assert::IsTrue(json.find(artifact::content_qualification_json(*zip.content_policy)) !=
                       std::string::npos);

        manifest.strict_game->content_policy =
            artifact::ContentQualification{artifact::sha256("release"), 0, 0};
        const auto release_report = fixture.root / "release.json";
        write(release_report, "release");
        const auto release =
            artifact::testing::ProductFixture::verified(manifest, fixture.stage, false, release_report);
        Assert::ExpectException<std::invalid_argument>(
            [&] { artifact::publish_verified(provider, request, release); });
        Assert::IsTrue(artifact::measure(latest) == qa_latest);
        const auto release_zip = artifact::export_zip(release, fixture.root / "release");
        Assert::IsTrue(zip.content == release_zip.content && zip.archive == release_zip.archive);
        artifact::DirectoryProvider release_provider(fixture.store, &release_zip);
        Assert::IsTrue(artifact::publish_verified(release_provider, request, release).location.key !=
                       first.location.key);

        fixture.product.manifest = qa.manifest();
        fixture.product.report = qa_report;
        const auto direct_qa = publish_directory(fixture.root / "direct", "qa", fixture.product);
        fixture.product.manifest = release.manifest();
        fixture.product.report = release_report;
        const auto direct_release = publish_directory(fixture.root / "direct", "qa", fixture.product);
        Assert::IsTrue(direct_qa.location.key != direct_release.location.key);

        const auto release_latest = artifact::measure(latest);
        Assert::IsTrue(release_latest != qa_latest);
        write(release_report, "altered report");
        const auto rejected = fixture.root / "rejected-export";
        Assert::ExpectException<std::runtime_error>([&] { artifact::export_zip(release, rejected); });
        Assert::IsFalse(fs::exists(rejected));
        Assert::ExpectException<std::runtime_error>(
            [&] { artifact::publish_verified(release_provider, request, release); });
        Assert::IsTrue(artifact::measure(latest) == release_latest);
        write(release_report, "release");
        write(fixture.stage / "game/artifact.pak", "altered after exporting");
        Assert::ExpectException<std::runtime_error>(
            [&] { artifact::publish_verified(release_provider, request, release); });
        Assert::IsTrue(artifact::measure(latest) == release_latest);
    }

    TEST_METHOD(UgsReuseRequiresVerifiedMatchingArchivesAndCodeInputs)
    {
        Fixture fixture;
        auto manifest = fixture.product.manifest;
        manifest.product = artifact::EditorBundle{};
        manifest.strict_game.reset();
        manifest.logical_name = "Editor";
        auto &origin = manifest.origin;
        origin.build->role = dh::build::BuildRole::Editor;
        origin.source_provider = artifact::SourceProvider::Perforce;
        origin.source_changelist = 3;
        origin.source_revision = "3";
        origin.engine_revision = "fixture";
        origin.engine_import_changelist = 6;
        origin.engine_import_sha256 = std::string(64, 'a');
        origin.engine_build_changelist = 6;
        origin.editor_code_changelist = 6;
        origin.stream_changelist = 6;
        origin.editor_stream_sha256 = std::string(64, 'b');
        origin.editor_inputs_sha256 = std::string(64, 'c');
        const auto build = [&] {
            return artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        };

        const auto first = build();
        const auto original = artifact::export_zip(first, fixture.root / "first");
        const auto retained = artifact::verify_zip_export(original.path, manifest, original.archive);
        Assert::IsTrue(retained.content == original.content && retained.archive == original.archive);
        const artifact::FileEvidence wrong_digest{original.archive.bytes, std::string(64, '0')};
        Assert::ExpectException<std::runtime_error>(
            [&] { artifact::verify_zip_export(original.path, manifest, wrong_digest); });
        const artifact::VerifiedEditorArchive previous{first, original};
        Assert::IsTrue(artifact::editor_archive_update(previous, {}) ==
                       artifact::EditorArchiveDecision::Publish);

        origin.source_changelist = 7;
        origin.source_revision = "7";
        origin.stream_changelist = 7;
        const auto content = build();
        const auto second = artifact::export_zip(content, fixture.root / "second");
        Assert::IsTrue(original.path.filename() == second.path.filename());
        Assert::IsTrue(artifact::editor_archive_update({content, second}, previous) ==
                       artifact::EditorArchiveDecision::Reuse);

        origin.editor_inputs_sha256 = std::string(64, 'd');
        const auto conflict = build();
        Assert::ExpectException<std::invalid_argument>(
            [&] { artifact::editor_archive_update({conflict, second}, previous); });

        origin.source_revision = "8";
        origin.source_changelist = 8;
        origin.stream_changelist = 8;
        origin.engine_build_changelist = 8;
        origin.editor_code_changelist = 8;
        const auto code = build();
        const auto third = artifact::export_zip(code, fixture.root / "third");
        Assert::IsTrue(artifact::editor_archive_update({code, third}, previous) ==
                       artifact::EditorArchiveDecision::Publish);
        Assert::ExpectException<std::invalid_argument>(
            [&] { artifact::editor_archive_update(previous, artifact::VerifiedEditorArchive{code, third}); });
        write(original.path, "corrupt");
        Assert::ExpectException<std::runtime_error>(
            [&] { artifact::editor_archive_update({code, third}, previous); });
    }

    TEST_METHOD(PublishesArchiveToDirectory)
    {
        Fixture fixture;
        const auto shared = environment_path(L"DARKHEPHY_QA_TEST_SHARE");
        const auto alias = environment_path(L"DARKHEPHY_TEST_ARCHIVE_SHARE_ALIAS");
        const auto parent = shared.empty() ? fixture.root : shared;
        const auto path = environment_path(L"DARKHEPHY_TEST_ARCHIVE_STORE");
        const auto root = path.empty() ? parent / "archive-store" : path;
        const auto spelling = root.generic_u8string();
        const auto store =
            artifact::resolve_destination(fixture.root, path.empty() ? parent : root.parent_path(),
                                          std::string(spelling.begin(), spelling.end()));
        Assert::IsFalse(fs::exists(store));
        const auto manifest = fixture.product.manifest;
        const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        const auto archive = artifact::export_zip(product, fixture.root / "exports");
        const auto publish = [&](const auto &source, const auto &zip, const fs::path &destination,
                                 artifact::ArchivePublication options,
                                 const std::function<void()> &checkpoint = {}) {
            artifact::DirectoryProvider provider(destination, &zip);
            const artifact::PublicationRequest request{"qa", source.manifest().product,
                                                       *source.manifest().origin.build,
                                                       source.manifest().logical_name, options};
            return artifact::publish_verified(provider, request, source, checkpoint);
        };
        using artifact::DirectoryTransfer;
        const artifact::ArchivePublication copy{DirectoryTransfer::Copy, true};
        const artifact::ArchivePublication move{DirectoryTransfer::Move, true};
        Assert::ExpectException<std::invalid_argument>(
            [&] { publish(product, archive, fixture.stage / "bad", copy); });
        Assert::IsFalse(fs::exists(fixture.stage / "bad"));

        const auto first = publish(product, archive, store, copy);
        const auto drop = drop_directory(first);
        const auto latest = store / "latest.json";
        const auto initial_latest = artifact::measure(latest);
        const auto expected = "{\"schema\":1,\"key\":\"" + first.location.key + "\",\"receipt\":\"builds/" +
                              first.location.key + "/receipt.json\"}\n";
        Assert::IsTrue(drop.parent_path().filename() == "builds" && drop.filename() == first.location.key);
        Assert::IsTrue(initial_latest.sha256 == artifact::sha256(expected));
        Assert::IsTrue(artifact::measure(drop / archive.path.filename()) == archive.archive);
        Assert::IsTrue(fs::is_regular_file(drop / "manifest.json") && fs::is_regular_file(archive.path));
        const auto alternate = alias.empty() ? store : alias / "archive-store";
        if (!alias.empty())
        {
            const auto unc = alternate.generic_u8string();
            const auto allowed =
                artifact::resolve_destination(fixture.root, alias, std::string(unc.begin(), unc.end()));
            Assert::IsTrue(fs::equivalent(allowed, store));
            Assert::IsTrue(artifact::contains_physical_path(alternate, store / "builds"));
        }

        Assert::IsTrue(publish(product, archive, alternate, copy).location.key == first.location.key);
        if (!path.empty())
        {
            // Retain only the verified fixture for the independent Python reader.
            return;
        }

        auto renamed = manifest;
        renamed.logical_name = "Harbor-release";
        const auto renamed_product = artifact::testing::ProductFixture::verified(renamed, fixture.stage);
        const auto renamed_archive = artifact::export_zip(renamed_product, fixture.root / "renamed");
        Assert::IsTrue(archive.content == renamed_archive.content);
        Assert::ExpectException<std::runtime_error>(
            [&] { publish(renamed_product, renamed_archive, store, move); });
        Assert::IsTrue(fs::exists(renamed_archive.path));
        Assert::IsTrue(artifact::measure(latest) == initial_latest);

        write(fixture.stage / "game/artifact.pak", "next build");
        auto changed = manifest;
        changed.files.begin()->second = artifact::measure(fixture.stage / "game/artifact.pak");
        const auto next_product = artifact::testing::ProductFixture::verified(changed, fixture.stage);
        const auto next_archive = artifact::export_zip(next_product, fixture.root / "next");
        Assert::ExpectException<std::runtime_error>([&] {
            publish(next_product, next_archive, store, move, [&] {
                if (std::distance(fs::directory_iterator(store / "builds"), fs::directory_iterator{}) == 2)
                {
                    throw std::runtime_error("Test interruption after immutable commit and before latest");
                }
            });
        });
        Assert::IsTrue(fs::exists(next_archive.path));
        Assert::IsTrue(artifact::measure(latest) == initial_latest);
        const auto orphan = store / ".darkhephy-staging-v1" / std::string(64, 'f');
        fs::create_directory(orphan);
        write(orphan / "partial.zip", "incomplete");
        const auto next = publish(next_product, next_archive, alternate, move);
        Assert::IsFalse(next.location.export_cleanup_pending);
        Assert::IsFalse(fs::exists(next_archive.path));
        Assert::IsFalse(fs::exists(orphan));
        Assert::IsTrue(artifact::measure(fixture.stage / "game/artifact.pak") ==
                       changed.files.begin()->second);
        Assert::IsTrue(publish(next_product, next_archive, store, move).location.key == next.location.key);
        const auto advanced = artifact::measure(latest);
        Assert::IsTrue(initial_latest != advanced);
        Assert::IsTrue(publish(product, archive, store, copy).location.key == first.location.key);
        Assert::IsTrue(artifact::measure(latest) == advanced);

        // Corruption is detected on replay and cannot promote a drop or delete the export.
        write(drop / archive.path.filename(), "tampered");
        Assert::ExpectException<std::runtime_error>([&] { publish(product, archive, store, move); });
        Assert::IsTrue(fs::exists(archive.path));
        Assert::IsTrue(artifact::measure(latest) == advanced);

        write(renamed_archive.path, "tampered");
        Assert::ExpectException<std::runtime_error>(
            [&] { publish(renamed_product, renamed_archive, parent / "tamper-store", copy); });
        Assert::IsFalse(fs::exists(parent / "tamper-store" / "latest.json"));
        Assert::IsTrue(fs::is_empty(parent / "tamper-store" / "builds"));

        const auto no_latest = parent / "no-latest";
        const auto independent = artifact::export_zip(next_product, fixture.root / "independent");
        std::promise<void> committing;
        std::promise<void> resume;
        auto proceed = resume.get_future();
        auto publisher = std::async(std::launch::async, [&] {
            bool paused = false;
            return publish(next_product, independent, no_latest, {}, [&] {
                if (!paused)
                {
                    paused = true;
                    committing.set_value();
                    proceed.wait();
                }
            });
        });
        if (committing.get_future().wait_for(std::chrono::seconds(10)) != std::future_status::ready)
        {
            resume.set_value();
            publisher.get();
            Assert::Fail(L"Archive publisher did not reach the transfer checkpoint");
        }

        const auto alternate_no_latest = alias.empty() ? no_latest : alias / "no-latest";
        auto contender = std::async(
            std::launch::async, [&] { return publish(next_product, independent, alternate_no_latest, {}); });
        const auto contention = contender.wait_for(std::chrono::milliseconds(200));
        resume.set_value();
        Assert::IsTrue(contention == std::future_status::timeout);
        Assert::IsTrue(publisher.get().location.key == contender.get().location.key);
        Assert::IsFalse(fs::exists(no_latest / "latest.json"));
    }

    TEST_METHOD(QualifiesExplicitSmbCredential)
    {
        const auto definition = environment_path(L"DARKHEPHY_TEST_SMB_DEFINITION");
        if (definition.empty())
        {
            return;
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
        dh::cli::OperatorProfile profile(std::getenv(dh::cli::profile_environment));
        const auto authorized = dh::cli::publication_destinations(definition, file, profile, &plan, true);
        const auto root = dh::from_utf8(profile.get()->allowed_roots.at(request.store));
        Fixture fixture;
        auto manifest = fixture.product.manifest;
        manifest.logical_name = request.logical_name;
        const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        const auto exported = artifact::export_zip(product, fixture.root / "exports");
        const auto network_logon = dh::cli::logon_smb(profile, definition, "drop", 2, *effect.credential, {});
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
            return;
        }

        const auto stage = work / "stage";
        const auto file = stage / "artifact.pak";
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

    TEST_METHOD(ExportsStoredZipWithExactInventoryAndStableIdentity)
    {
        Fixture fixture;
        const std::string unicode = "game/\xc3\xa9/empty";
        const auto empty = fixture.stage / dh::from_utf8(unicode);
        fs::create_directories(empty.parent_path());
        write(empty, "");
        auto &manifest = fixture.product.manifest;
        manifest.files.emplace(unicode, artifact::measure(empty));
        const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);

        auto output = environment_path(L"DARKHEPHY_TEST_ZIP_OUTPUT");
        if (output.empty())
        {
            output = fixture.root / "exports";
        }

        const auto first = artifact::export_zip(product, output);
        Assert::IsTrue(first.path.filename() == "Harbor-Win64-Development.zip");
        Assert::IsTrue(fs::equivalent(first.path.parent_path(), output),
                       L"The export belongs to the requested directory.");
        Assert::IsTrue(first.archive == artifact::measure(first.path));
        Assert::IsTrue(first.content == artifact::content_identity(manifest));
        Assert::IsTrue(first.archive == artifact::verify_zip(first.path, manifest.files));
        Assert::ExpectException<std::runtime_error>([&] { artifact::export_zip(product, output); });

        manifest.logical_name = "Custom name";
        const auto named = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        const auto second = artifact::export_zip(named, fixture.root / "repeat");
        Assert::IsTrue(second.path.filename() == "Custom name.zip");
        Assert::IsTrue(first.archive == second.archive);
        Assert::IsTrue(first.content == second.content);
    }

    TEST_METHOD(ExportsZip64AtTheFileSizeAndOffsetSentinels)
    {
        const auto output = environment_path(L"DARKHEPHY_TEST_ZIP64_SIZE_OUTPUT");
        if (output.empty())
        {
            Logger::WriteMessage(L"Set DARKHEPHY_TEST_ZIP64_SIZE_OUTPUT for the real 4 GiB ZIP64 case.");
            return;
        }

        Fixture fixture;
        auto &manifest = fixture.product.manifest;
        const auto large = fixture.stage / "boundary.bin";
        constexpr auto size = std::uint64_t{UINT32_MAX};
        write(large, "start");
        fs::resize_file(large, size);
        const auto evidence = artifact::measure(large);
        Assert::AreEqual(size, evidence.bytes);
        manifest.files.emplace("boundary.bin", evidence);
        const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        const auto archive = artifact::export_zip(product, output);
        Assert::IsTrue(archive.archive.bytes > size);
    }

    TEST_METHOD(ExportsZip64AtTheEntryCountSentinel)
    {
        const auto output = environment_path(L"DARKHEPHY_TEST_ZIP64_COUNT_OUTPUT");
        if (output.empty())
        {
            Logger::WriteMessage(L"Set DARKHEPHY_TEST_ZIP64_COUNT_OUTPUT for the 65,535 entry ZIP64 case.");
            return;
        }

        Fixture fixture;
        auto &manifest = fixture.product.manifest;
        constexpr unsigned zip64_count = UINT16_MAX;
        const artifact::FileEvidence empty{0, artifact::sha256("")};
        for (unsigned index = 1; index < zip64_count; ++index)
        {
            const auto name = "game/" + std::to_string(index);
            write(fixture.stage / dh::from_utf8(name), "");
            manifest.files.emplace(name, empty);
        }

        Assert::IsTrue(manifest.files.size() == zip64_count);
        const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
        artifact::export_zip(product, output);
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
            artifact::export_zip(product, output, [&] {
                if (!inserted &&
                    std::ranges::any_of(fs::directory_iterator(fixture.root),
                                        [](const auto &entry) { return entry.path().extension() == ".tmp"; }))
                {
                    Assert::IsTrue(fs::is_empty(output));
                    write(destination, "owned by another writer");
                    inserted = true;
                }
            });
        });
        Assert::IsTrue(inserted);
        Assert::IsTrue(artifact::measure(destination).sha256 == artifact::sha256("owned by another writer"));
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
        const auto export_fixture = [&] { return artifact::export_zip(product, output); };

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
            [&] { artifact::export_zip(product, fixture.stage / "exports"); });
        unsigned calls = 0;
        Assert::ExpectException<std::runtime_error>([&] {
            artifact::export_zip(product, output, [&] {
                if (++calls == 4)
                {
                    throw std::runtime_error("cancelled");
                }
            });
        });
        Assert::IsTrue(!fs::exists(output) || fs::is_empty(output));

        for (auto name :
             {"../outside", "GAME/another", "game/ARTIFACT.PAK", "game/artifact.pak/child", "NUL.txt"})
        {
            auto unsafe = manifest;
            unsafe.files.emplace(name, manifest.files.begin()->second);
            const auto bad = artifact::testing::ProductFixture::verified(unsafe, fixture.stage);
            Assert::ExpectException<std::invalid_argument>([&] { artifact::export_zip(bad, output); });
        }

        const auto archive = export_fixture();
        {
            std::fstream bytes(archive.path, std::ios::binary | std::ios::in | std::ios::out);
            bytes.seekp(30 + std::string_view("game/artifact.pak").size());
            bytes.put('z');
        }

        Assert::ExpectException<std::runtime_error>(
            [&] { artifact::verify_zip(archive.path, manifest.files); });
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
            [&] { artifact::verify_zip(retry.path, manifest.files); });
        fs::remove(retry.path);
        const auto complete = export_fixture();
        fs::resize_file(complete.path, complete.archive.bytes - 1);
        Assert::ExpectException<std::runtime_error>(
            [&] { artifact::verify_zip(complete.path, manifest.files); });
    }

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

        dh::cli::OperatorProfile profile(nullptr);
        const auto destinations = dh::cli::publication_destinations(definition, file, profile, &plan, true);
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

    TEST_METHOD(IdentifiesContentIndependentOfOriginAndRejectsInvalidProductRoles)
    {
        Fixture fixture;
        using dh::build::BuildRole;
        artifact::Manifest manifest{
            artifact::GamePackage{BuildRole::Game}, {}, fixture.product.manifest.files};
        const auto first = artifact::content_identity(manifest);
        constexpr std::string_view canonical =
            R"({"schema":1,"product":"game-package","role":"game","files":[{"path":"game/artifact.pak","bytes":3,"sha256":"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}]})";
        Assert::IsTrue(first.sha256 == artifact::sha256(canonical));

        manifest.origin.project = "AnotherProject";
        manifest.origin.source_provider = artifact::SourceProvider::Git;
        manifest.origin.source_revision = "known-source-revision";
        Assert::IsTrue(artifact::source_provider_name(*manifest.origin.source_provider) == "git");
        Assert::IsTrue(first == artifact::content_identity(manifest));
        ++manifest.files.begin()->second.bytes;
        Assert::IsTrue(first != artifact::content_identity(manifest));
        --manifest.files.begin()->second.bytes;

        manifest.product = artifact::GamePackage{BuildRole::Client};
        Assert::IsTrue(first != artifact::content_identity(manifest));
        manifest.product = artifact::GamePackage{BuildRole::Server};
        Assert::IsTrue(first != artifact::content_identity(manifest));
        manifest.product = artifact::EditorBundle{};
        Assert::IsTrue(first != artifact::content_identity(manifest));
        manifest.product = artifact::ToolBundle{};
        Assert::IsTrue(first != artifact::content_identity(manifest));

        manifest.product = artifact::GamePackage{BuildRole::Editor};
        Assert::ExpectException<std::invalid_argument>([&] { artifact::content_identity(manifest); });
    }

    TEST_METHOD(PerforceReceiptKeepsProjectCodeAndEngineChangesDistinct)
    {
        Fixture fixture;
        auto &origin = fixture.product.manifest.origin;
        origin.source_provider = artifact::SourceProvider::Perforce;
        origin.source_revision = "14";
        origin.source_changelist = 14;
        origin.source_code_changelist = 11;
        origin.engine_revision = "fixture-epic-revision";
        origin.engine_build_changelist = 0;
        origin.engine_import_changelist = 8;
        origin.engine_import_sha256 = std::string(64, 'a');
        const auto receipt = publish_directory(fixture.store, "qa", fixture.product);
        std::ifstream file(dh::from_utf8(receipt.location.reference), std::ios::binary);
        const std::string contents{std::istreambuf_iterator<char>(file), {}};
        Assert::IsTrue(contents.find(R"("source_provider":"perforce")") != std::string::npos);
        Assert::IsTrue(contents.find(R"("source_changelist":14)") != std::string::npos);
        Assert::IsTrue(contents.find(R"("source_code_changelist":11)") != std::string::npos);
        Assert::IsTrue(contents.find(R"("engine_build_changelist":0)") != std::string::npos);
        Assert::IsTrue(contents.find(R"("engine_import_changelist":8)") != std::string::npos);
        origin.source_code_changelist = 15;
        Assert::ExpectException<std::invalid_argument>(
            [&] { publish_directory(fixture.store, "qa", fixture.product); });
    }

    TEST_METHOD(ProductSpecificVerificationPrecedesAnyProviderCall)
    {
        Fixture fixture;
        auto manifest = fixture.product.manifest;
        artifact::PublicationRequest request{"qa", manifest.product, manifest.origin.build.value()};
        RecordingProvider provider;
        const auto publish = [&] {
            const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
            return artifact::publish_verified(provider, request, product);
        };

        manifest.strict_game.reset();
        Assert::ExpectException<std::invalid_argument>([&] { publish(); });

        using dh::build::BuildRole;
        manifest.product = request.product = artifact::EditorBundle{};
        manifest.origin.build->role = request.planned_build.role = BuildRole::Editor;
        Assert::ExpectException<std::invalid_argument>([&] { publish(); });

        manifest.product = request.product = artifact::ToolBundle{};
        manifest.origin.build->role = request.planned_build.role = BuildRole::Program;
        Assert::ExpectException<std::invalid_argument>([&] { publish(); });

        manifest = fixture.product.manifest;
        request = {"qa", manifest.product, manifest.origin.build.value()};
        request.planned_build.target = "WrongBuild";
        Assert::ExpectException<std::runtime_error>([&] { publish(); });
        request.planned_build = manifest.origin.build.value();

        manifest.strict_game->boot_scene = "/Game/Maps/Unverified";
        Assert::ExpectException<std::invalid_argument>([&] { publish(); });
        manifest.strict_game = fixture.product.manifest.strict_game;
        manifest.origin.source_revision = "";
        Assert::ExpectException<std::invalid_argument>([&] { publish(); });
        manifest.origin.source_revision.reset();
        Assert::AreEqual(size_t{0}, provider.calls);

        request.logical_name = "harbor-preview";
        const auto first = publish();
        request.logical_name = "harbor-release";
        const auto second = publish();
        Assert::AreEqual(size_t{2}, provider.calls);
        Assert::IsTrue(provider.name == request.logical_name);
        Assert::IsTrue(first.content == second.content);

        manifest.logical_name = "wrong-name";
        Assert::ExpectException<std::invalid_argument>([&] { publish(); });
        request.logical_name = manifest.logical_name = "release";
        Assert::IsTrue(publish().content == first.content);
        request.logical_name = "../unsafe";
        Assert::ExpectException<std::invalid_argument>([&] { publish(); });
        Assert::AreEqual(size_t{3}, provider.calls);
    }

    TEST_METHOD(DefaultLogicalNamesDistinguishProductsAndPreserveExactTargets)
    {
        using dh::build::BuildRole;
        auto origin = test_manifest({}).origin;
        origin.project = "HarborGame.uproject";
        origin.build->target.reset();
        Assert::IsTrue(artifact::default_logical_name(artifact::GamePackage{BuildRole::Game}, origin) ==
                       "HarborGame-Win64-Development");
        origin.build->role = BuildRole::Client;
        Assert::IsTrue(artifact::default_logical_name(artifact::GamePackage{BuildRole::Client}, origin) ==
                       "HarborGameClient-Win64-Development");
        origin.build->role = BuildRole::Server;
        Assert::IsTrue(artifact::default_logical_name(artifact::GamePackage{BuildRole::Server}, origin) ==
                       "HarborGameServer-Win64-Development");
        origin.build->role = BuildRole::Editor;
        origin.project = "HarborGameEditor.uproject";
        Assert::IsTrue(artifact::default_logical_name(artifact::EditorBundle{}, origin) ==
                       "HarborGameEditor-Win64-Development");
        origin.project = "HarborGame.uproject";
        Assert::IsTrue(artifact::default_logical_name(artifact::EditorBundle{}, origin) ==
                       "HarborGameEditor-Win64-Development");
        origin.build->target = "StudioTools";
        Assert::IsTrue(artifact::default_logical_name(artifact::EditorBundle{}, origin) ==
                       "StudioTools-Win64-Development");
    }

    TEST_METHOD(CommitsBytesAndReplaysTheSameReceipt)
    {
        Fixture fixture;
        const auto &file = fixture.product.manifest.files.begin()->second;
        Assert::AreEqual("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                         file.sha256.c_str());
        Assert::IsTrue(file.bytes == 3);
        const auto first = publish_directory(fixture.store, "qa", fixture.product);
        artifact::DirectoryProvider provider(fixture.store);
        auto manifest = fixture.product.manifest;
        const auto rename = [&](std::string name) {
            manifest.logical_name = std::move(name);
            const auto product = artifact::testing::ProductFixture::verified(manifest, fixture.stage);
            const artifact::PublicationRequest request{"qa", manifest.product, *manifest.origin.build,
                                                       manifest.logical_name};
            return artifact::publish_verified(provider, request, product);
        };
        const auto second = rename("Harbor-preview");
        const auto third = rename("Harbor-release");
        Assert::IsTrue(first.content == second.content && first.content == third.content);
        Assert::IsTrue(first.location.reference == third.location.reference);
        constexpr std::string_view existing_manifest =
            R"({"schema":2,"store":"qa","type":"unreal-selected-scene-pak","identity":{"engine":"unreal","role":"game","configuration":"development","platform":"windows","architecture":"x64","target":"Harbor","engine_build":"fixture-engine-build"},"files":[{"path":"game/artifact.pak","bytes":3,"sha256":"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}]})";
        const auto existing_key = artifact::sha256(existing_manifest);
        const auto existing_receipt = "{\"key\":" + artifact::json_string(existing_key) +
                                      ",\"manifest\":" + std::string(existing_manifest) + "}\n";
        Assert::IsTrue(first.location.key == existing_key);
        Assert::IsTrue(artifact::measure(dh::from_utf8(first.location.reference)).sha256 ==
                       artifact::sha256(existing_receipt));
        Assert::IsTrue(first.location.key == second.location.key &&
                       drop_directory(first) == drop_directory(second));
        Assert::IsTrue(artifact::measure(drop_directory(first) / "files/game/artifact.pak") == file);
        Assert::AreEqual(size_t{1}, complete_drops(fixture.store));

        const auto different_namespace = publish_directory(fixture.store, "release", fixture.product);
        Assert::IsTrue(first.location.key != different_namespace.location.key);
        Assert::IsTrue(first.content == different_namespace.content);
    }

    TEST_METHOD(UsesCanonicalIdentityAndFileEvidenceForNewDrops)
    {
        using namespace dh::build;
        Fixture fixture;
        fixture.product.manifest.origin.build = Identity{"test-engine",
                                                         BuildRole::Game,
                                                         BuildConfiguration::Development,
                                                         TargetPlatform::Windows,
                                                         Architecture::X64,
                                                         "Harbor",
                                                         "1"};
        const auto development = publish_directory(fixture.store, "qa", fixture.product);
        const auto repeat = publish_directory(fixture.store, "qa", fixture.product);
        Assert::IsTrue(development.location.key == repeat.location.key &&
                       drop_directory(development) == drop_directory(repeat));

        const auto assert_distinct = [&](const Identity &identity) {
            auto variant = fixture.product;
            variant.manifest.origin.build = identity;
            const auto committed = publish_directory(fixture.store, "qa", variant);
            Assert::IsTrue(development.location.key != committed.location.key);
            Assert::IsTrue(artifact::measure(drop_directory(committed) / "files/game/artifact.pak") ==
                           fixture.product.manifest.files.begin()->second);
            std::ifstream file(drop_directory(committed) / artifact::receipt_filename, std::ios::binary);
            const std::string receipt(std::istreambuf_iterator<char>{file}, {});
            Assert::IsTrue(receipt.find("\"schema\":2") != std::string::npos);
            Assert::IsTrue(receipt.find(artifact::identity_json(identity)) != std::string::npos);
        };
        const auto base = fixture.product.manifest.origin.build.value();
        auto variant = base;
        variant.configuration = BuildConfiguration::Shipping;
        assert_distinct(variant);
        variant.configuration = BuildConfiguration::DebugGame;
        assert_distinct(variant);
        variant = base;
        variant.target = "OtherTarget";
        assert_distinct(variant);
        variant = base;
        variant.engine_build = "2";
        assert_distinct(variant);
        fixture.product.manifest.origin.build->architecture = Architecture::Arm64;
        Assert::ExpectException<std::invalid_argument>(
            [&] { publish_directory(fixture.store, "qa", fixture.product); });
        fixture.product.manifest.origin.build = base;

        write(fixture.stage / "game/artifact.pak", "xyz");
        Assert::ExpectException<std::runtime_error>(
            [&] { publish_directory(fixture.store, "qa", fixture.product); });
        Assert::AreEqual(size_t{5}, complete_drops(fixture.store));
        Assert::IsTrue(artifact::measure(drop_directory(development) / "files/game/artifact.pak") ==
                       fixture.product.manifest.files.begin()->second);
    }

    TEST_METHOD(ReplaysHistoricalReceiptWithoutChangingIt)
    {
        using namespace dh::build;
        Fixture fixture;
        constexpr std::string_view historical_manifest =
            R"({"schema":1,"store":"qa","type":"unreal-win64-development-legacy-pak","files":[{"path":"game/artifact.pak","bytes":3,"sha256":"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}]})";
        const auto key = artifact::sha256(historical_manifest);
        const auto old_drop = fixture.store / key;
        const auto marker = old_drop / artifact::receipt_filename;
        fs::create_directories(old_drop / "files/game");
        write(old_drop / "files/game/artifact.pak", "abc");
        const auto historical_receipt = "{\"key\":" + artifact::json_string(key) +
                                        ",\"manifest\":" + std::string(historical_manifest) + "}\n";
        write(marker, historical_receipt);
        const auto old_evidence = artifact::measure(marker);

        fixture.product.legacy_schema1 = true;
        fixture.product.manifest.logical_name = "Harbor-legacy";
        fixture.product.manifest.origin.build = Identity{
            "test-engine",     BuildRole::Game, BuildConfiguration::Development, TargetPlatform::Windows,
            Architecture::X64, "Harbor",        "fixture-engine-build"};
        const auto result = publish_directory(fixture.store, "qa", fixture.product);
        Assert::IsTrue(result.location.key == key && drop_directory(result) == old_drop);
        Assert::IsTrue(artifact::measure(marker) == old_evidence);
        Assert::AreEqual(size_t{1}, complete_drops(fixture.store));

        auto shipping = fixture.product;
        shipping.manifest.origin.build->configuration = BuildConfiguration::Shipping;
        shipping.legacy_schema1 = false;
        const auto qualified = publish_directory(fixture.store, "qa", shipping);
        Assert::IsTrue(qualified.location.key != key);
        write(marker, "{}");
        Assert::ExpectException<std::runtime_error>(
            [&] { publish_directory(fixture.store, "qa", fixture.product); });
        Assert::AreEqual(size_t{2}, complete_drops(fixture.store));
    }

    TEST_METHOD(RejectsMissingExtraAndTamperedSourceBytes)
    {
        Fixture fixture;
        const auto file = fixture.stage / "game/artifact.pak";
        const auto publish = [&] { publish_directory(fixture.store, "qa", fixture.product); };
        write(file, "xyz");
        Assert::ExpectException<std::runtime_error>(publish);
        fs::remove(file);
        Assert::ExpectException<std::runtime_error>(publish);
        write(file, "abc");
        write(fixture.stage / "extra.pak", "extra");
        Assert::ExpectException<std::runtime_error>(publish);
        Assert::AreEqual(size_t{0}, complete_drops(fixture.store));
    }

    TEST_METHOD(FailsClosedOnCommittedReceiptOrPayloadConflict)
    {
        Fixture fixture;
        auto receipt = publish_directory(fixture.store, "qa", fixture.product);
        write(drop_directory(receipt) / "files/game/artifact.pak", "xyz");
        const auto publish = [&] { publish_directory(fixture.store, "qa", fixture.product); };
        Assert::ExpectException<std::runtime_error>(publish);
        Assert::AreEqual(
            "3608bca1e44ea6c4d268eb6db02260269892c0b42b86bbf1e77a6fa16c3c9282",
            artifact::measure(drop_directory(receipt) / "files/game/artifact.pak").sha256.c_str());
        write(drop_directory(receipt) / "files/game/artifact.pak", "abc");
        write(drop_directory(receipt) / artifact::receipt_filename, "{}");
        Assert::ExpectException<std::runtime_error>(publish);
    }

    TEST_METHOD(InterruptionMidCopyLeavesOnlyUncommittedStateAndRetryRecovers)
    {
        Fixture fixture;
        const auto file = fixture.stage / "game/artifact.pak";
        write(file, std::string(3 * 1024 * 1024, 'x'));
        fixture.product.manifest.files.begin()->second = artifact::measure(file);
        const auto control = publish_directory(fixture.root / "control", "qa", fixture.product);
        unsigned calls = 0;
        Assert::ExpectException<std::runtime_error>([&] {
            publish_directory(fixture.store, "qa", fixture.product, [&] {
                if (++calls == 2)
                {
                    Assert::AreEqual(size_t{0}, complete_drops(fixture.store));
                    throw std::runtime_error("Test cancellation during copy");
                }
            });
        });
        Assert::AreEqual(size_t{0}, complete_drops(fixture.store));

        const auto abandoned = fixture.store / ".darkhephy-staging-v1" / control.location.key;
        fs::create_directories(abandoned / "files/game");
        write(abandoned / "files/game/artifact.pak", "partial");
        write(abandoned / artifact::receipt_filename, "uncommitted");
        const auto different_key = fixture.store / ".darkhephy-staging-v1" / std::string(64, 'a');
        fs::create_directory(different_key);
        const auto recovered = publish_directory(fixture.store, "qa", fixture.product);
        Assert::IsFalse(fs::exists(abandoned));
        Assert::IsFalse(fs::exists(different_key));
        Assert::IsTrue(recovered.location.key == control.location.key);
        Assert::AreEqual(size_t{1}, complete_drops(fixture.store));
    }

    TEST_METHOD(ConcurrentPublishersConvergeOnOneCommit)
    {
        Fixture fixture;
        std::promise<void> copying;
        std::promise<void> resume;
        auto proceed = resume.get_future();
        auto first = std::async(std::launch::async, [&] {
            bool paused = false;
            return publish_directory(fixture.store, "qa", fixture.product, [&] {
                if (!paused)
                {
                    paused = true;
                    copying.set_value();
                    proceed.wait();
                }
            });
        });
        if (copying.get_future().wait_for(std::chrono::seconds(10)) != std::future_status::ready)
        {
            resume.set_value();
            first.get();
            Assert::Fail(L"Publisher did not reach the copy checkpoint");
        }

        auto second = std::async(std::launch::async,
                                 [&] { return publish_directory(fixture.store, "qa", fixture.product); });
        const auto second_status = second.wait_for(std::chrono::milliseconds(200));
        resume.set_value();
        Assert::IsTrue(second_status == std::future_status::timeout);
        Assert::IsTrue(first.get().location.key == second.get().location.key);
        Assert::AreEqual(size_t{1}, complete_drops(fixture.store));
    }

    TEST_METHOD(QualificationPublisherWorker)
    {
        const fs::path control = environment_path(L"DARKHEPHY_TEST_PUBLISH_WORKER");
        if (control.empty())
        {
            Logger::WriteMessage(L"Run this worker through the Python directory store qualification.");
            return;
        }

        Assert::IsTrue(control.is_absolute() && fs::is_directory(control));
        const auto mode = control.filename();
        Assert::IsTrue(mode == L"interrupt" || mode == L"retry" || mode == L"contender");
        const auto root = environment_path(L"DARKHEPHY_TEST_PUBLISH_ROOT");
        const auto store = artifact::resolve_destination(root, root, "qa");
        const auto stage = control.parent_path() / "stage";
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

    TEST_METHOD(RejectsHardLinkedSourceAndUnownedStaging)
    {
        Fixture fixture;
        const auto link = fixture.root / "link.pak";
        fs::create_hard_link(fixture.stage / "game/artifact.pak", link);
        const auto publish = [&] { publish_directory(fixture.store, "qa", fixture.product); };
        Assert::ExpectException<std::invalid_argument>(publish);
        Assert::AreEqual(size_t{0}, complete_drops(fixture.store));

        fs::remove(link);
        const auto reserved = fixture.root / "another-store/.darkhephy-staging-v1";
        fs::create_directories(reserved);
        write(reserved / "existing", "keep");
        Assert::ExpectException<std::runtime_error>(
            [&] { publish_directory(reserved.parent_path(), "qa", fixture.product); });
        Assert::IsTrue(fs::is_regular_file(reserved / "existing"));
    }

    TEST_METHOD(RejectsEscapesAndUnsafeOrCollidingManifestPathsBeforeCreatingStore)
    {
        Fixture fixture;
        Assert::ExpectException<std::invalid_argument>(
            [&] { artifact::resolve_destination(fixture.root, fixture.root, "../outside"); });
        Assert::ExpectException<std::invalid_argument>(
            [&] { artifact::resolve_destination(fixture.root, fixture.stage, "store"); });
        const auto canonical_store = fs::canonical(fixture.root) / fixture.store.filename();
        Assert::IsTrue(artifact::resolve_destination(fixture.root, fixture.root, "store") == canonical_store,
                       L"Resolve the existing parent canonically and preserve the new store name.");
        for (const auto *name : {"../escape", "C:/escape", "game\\file", "game//file", "game/CON.txt",
                                 "game/artifact.pak:ads", "game/Artifact.pak", "Game/extra.pak", "game"})
        {
            auto unsafe = fixture.product;
            unsafe.manifest.files.emplace(name, fixture.product.manifest.files.begin()->second);
            Assert::ExpectException<std::invalid_argument>(
                [&] { publish_directory(fixture.store, "qa", unsafe); });
            Assert::IsFalse(fs::exists(fixture.store));
        }
    }
};
} // namespace tests
