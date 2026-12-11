#include "../src/artifacts.hpp"
#include "../src/cli_publication.hpp"
#include <CppUnitTest.h>
#include <Windows.h>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <future>
#include <stdexcept>
#include <thread>

namespace fs = std::filesystem;
namespace artifact = dh::artifacts;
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

struct Fixture
{
    fs::path root;
    fs::path stage;
    fs::path store;
    artifact::VerifiedProduct product;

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
        product = {"test-game", stage, {{"game/artifact.pak", artifact::measure(file)}}};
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
        Assert::AreEqual(size_t{1}, destinations.size());
        const auto expected = fs::canonical(fixture.root) / "drops" / "qa";
        Assert::AreEqual(expected.c_str(), destinations.at("qa").c_str());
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
pipeline drop { package { scenes = [@harbor] strict = true } publish { to = @qa } }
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
        const auto &path = destinations.at(publication.store);
        Assert::IsTrue(path == fs::canonical(fixture.root) / "artifacts" / "preview" / "42");
        Assert::IsFalse(fs::exists(path));
        fixture.product.identity = publication.identity;
        fixture.product.identity->target = "Harbor";
        fixture.product.identity->engine_build = "1";
        Assert::IsTrue(fixture.product.identity->matches(publication.identity));
        const auto receipt = artifact::put_verified(path, publication.store, fixture.product);
        Assert::IsTrue(receipt.directory.parent_path() == path);
        Assert::IsTrue(artifact::measure(receipt.directory / "files/game/artifact.pak") ==
                       fixture.product.files.begin()->second);
    }

    TEST_METHOD(CommitsBytesAndReplaysTheSameReceipt)
    {
        Fixture fixture;
        const auto &file = fixture.product.files.begin()->second;
        Assert::AreEqual("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                         file.sha256.c_str());
        Assert::IsTrue(file.bytes == 3);
        const auto first = artifact::put_verified(fixture.store, "qa", fixture.product);
        const auto second = artifact::put_verified(fixture.store, "qa", fixture.product);
        Assert::IsTrue(first.key == second.key && first.directory == second.directory);
        Assert::IsTrue(artifact::measure(first.directory / "files/game/artifact.pak") == file);
        Assert::AreEqual(size_t{1}, complete_drops(fixture.store));

        const auto different_namespace = artifact::put_verified(fixture.store, "release", fixture.product);
        Assert::IsTrue(first.key != different_namespace.key);
    }

    TEST_METHOD(UsesCanonicalIdentityAndFileEvidenceForNewDrops)
    {
        using namespace dh::build;
        Fixture fixture;
        fixture.product.identity = Identity{"test-engine",
                                            BuildRole::Game,
                                            BuildConfiguration::Development,
                                            TargetPlatform::Windows,
                                            Architecture::X64,
                                            "Harbor",
                                            "1"};
        const auto development = artifact::put_verified(fixture.store, "qa", fixture.product);
        const auto repeat = artifact::put_verified(fixture.store, "qa", fixture.product);
        Assert::IsTrue(development.key == repeat.key && development.directory == repeat.directory);

        const auto assert_distinct = [&](const Identity &identity) {
            auto variant = fixture.product;
            variant.identity = identity;
            const auto committed = artifact::put_verified(fixture.store, "qa", variant);
            Assert::IsTrue(development.key != committed.key);
            Assert::IsTrue(artifact::measure(committed.directory / "files/game/artifact.pak") ==
                           fixture.product.files.begin()->second);
            std::ifstream file(committed.directory / artifact::receipt_filename, std::ios::binary);
            const std::string receipt(std::istreambuf_iterator<char>{file}, {});
            Assert::IsTrue(receipt.find("\"schema\":2") != std::string::npos);
            Assert::IsTrue(receipt.find(artifact::identity_json(identity)) != std::string::npos);
        };
        const auto base = fixture.product.identity.value();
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
        variant = base;
        variant.architecture = Architecture::Arm64;
        assert_distinct(variant);

        write(fixture.stage / "game/artifact.pak", "xyz");
        Assert::ExpectException<std::runtime_error>(
            [&] { artifact::put_verified(fixture.store, "qa", fixture.product); });
        Assert::AreEqual(size_t{6}, complete_drops(fixture.store));
        Assert::IsTrue(artifact::measure(development.directory / "files/game/artifact.pak") ==
                       fixture.product.files.begin()->second);
    }

    TEST_METHOD(ReplaysHistoricalReceiptWithoutChangingIt)
    {
        using namespace dh::build;
        Fixture fixture;
        constexpr std::string_view historical_manifest =
            R"({"schema":1,"store":"qa","type":"test-game","files":[{"path":"game/artifact.pak","bytes":3,"sha256":"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}]})";
        const auto key = artifact::sha256(historical_manifest);
        const auto old_drop = fixture.store / key;
        const auto marker = old_drop / artifact::receipt_filename;
        fs::create_directories(old_drop / "files/game");
        write(old_drop / "files/game/artifact.pak", "abc");
        const auto historical_receipt = "{\"key\":" + artifact::json_string(key) +
                                        ",\"manifest\":" + std::string(historical_manifest) + "}\n";
        write(marker, historical_receipt);
        const auto old_evidence = artifact::measure(marker);

        fixture.product.legacy_type = fixture.product.type;
        fixture.product.type = "test-game-with-identity";
        fixture.product.identity =
            Identity{"test-engine",           BuildRole::Game,   BuildConfiguration::Development,
                     TargetPlatform::Windows, Architecture::X64, "Harbor"};
        const auto result = artifact::put_verified(fixture.store, "qa", fixture.product);
        Assert::IsTrue(result.key.digest == key && result.directory == old_drop);
        Assert::IsTrue(artifact::measure(marker) == old_evidence);
        Assert::AreEqual(size_t{1}, complete_drops(fixture.store));

        auto shipping = fixture.product;
        shipping.identity->configuration = BuildConfiguration::Shipping;
        shipping.legacy_type.reset();
        const auto qualified = artifact::put_verified(fixture.store, "qa", shipping);
        Assert::IsTrue(qualified.key.digest != key);
        write(marker, "{}");
        Assert::ExpectException<std::runtime_error>(
            [&] { artifact::put_verified(fixture.store, "qa", fixture.product); });
        Assert::AreEqual(size_t{2}, complete_drops(fixture.store));
    }

    TEST_METHOD(RejectsMissingExtraAndTamperedSourceBytes)
    {
        Fixture fixture;
        const auto file = fixture.stage / "game/artifact.pak";
        const auto publish = [&] { artifact::put_verified(fixture.store, "qa", fixture.product); };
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
        auto receipt = artifact::put_verified(fixture.store, "qa", fixture.product);
        write(receipt.directory / "files/game/artifact.pak", "xyz");
        const auto publish = [&] { artifact::put_verified(fixture.store, "qa", fixture.product); };
        Assert::ExpectException<std::runtime_error>(publish);
        Assert::AreEqual("3608bca1e44ea6c4d268eb6db02260269892c0b42b86bbf1e77a6fa16c3c9282",
                         artifact::measure(receipt.directory / "files/game/artifact.pak").sha256.c_str());
        write(receipt.directory / "files/game/artifact.pak", "abc");
        write(receipt.directory / artifact::receipt_filename, "{}");
        Assert::ExpectException<std::runtime_error>(publish);
    }

    TEST_METHOD(InterruptionMidCopyLeavesOnlyUncommittedStateAndRetryRecovers)
    {
        Fixture fixture;
        const auto file = fixture.stage / "game/artifact.pak";
        write(file, std::string(3 * 1024 * 1024, 'x'));
        fixture.product.files.begin()->second = artifact::measure(file);
        const auto control = artifact::put_verified(fixture.root / "control", "qa", fixture.product);
        unsigned calls = 0;
        Assert::ExpectException<std::runtime_error>([&] {
            artifact::put_verified(fixture.store, "qa", fixture.product, [&] {
                if (++calls == 2)
                {
                    Assert::AreEqual(size_t{0}, complete_drops(fixture.store));
                    throw std::runtime_error("Test cancellation during copy");
                }
            });
        });
        Assert::AreEqual(size_t{0}, complete_drops(fixture.store));

        const auto abandoned = fixture.store / ".darkhephy-staging-v1" / control.key.digest;
        fs::create_directories(abandoned / "files/game");
        write(abandoned / "files/game/artifact.pak", "partial");
        write(abandoned / artifact::receipt_filename, "uncommitted");
        const auto different_key = fixture.store / ".darkhephy-staging-v1" / std::string(64, 'a');
        fs::create_directory(different_key);
        const auto recovered = artifact::put_verified(fixture.store, "qa", fixture.product);
        Assert::IsFalse(fs::exists(abandoned));
        Assert::IsFalse(fs::exists(different_key));
        Assert::IsTrue(recovered.key == control.key);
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
            return artifact::put_verified(fixture.store, "qa", fixture.product, [&] {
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

        auto second = std::async(
            std::launch::async, [&] { return artifact::put_verified(fixture.store, "qa", fixture.product); });
        const auto second_status = second.wait_for(std::chrono::milliseconds(200));
        resume.set_value();
        Assert::IsTrue(second_status == std::future_status::timeout);
        Assert::IsTrue(first.get().key == second.get().key);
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
        const artifact::VerifiedProduct product{
            "qualification-game", stage, {{"artifact.pak", artifact::measure(stage / "artifact.pak")}}};
        write(control / "pid", std::to_string(GetCurrentProcessId()));
        unsigned calls = 0;
        const auto receipt = artifact::put_verified(store, "qa", product, [&] {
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
        write(control / "key", receipt.key.digest);
    }

    TEST_METHOD(RejectsHardLinkedSourceAndUnownedStaging)
    {
        Fixture fixture;
        const auto link = fixture.root / "link.pak";
        fs::create_hard_link(fixture.stage / "game/artifact.pak", link);
        const auto publish = [&] { artifact::put_verified(fixture.store, "qa", fixture.product); };
        Assert::ExpectException<std::invalid_argument>(publish);
        Assert::AreEqual(size_t{0}, complete_drops(fixture.store));

        fs::remove(link);
        const auto reserved = fixture.root / "another-store/.darkhephy-staging-v1";
        fs::create_directories(reserved);
        write(reserved / "existing", "keep");
        Assert::ExpectException<std::runtime_error>(
            [&] { artifact::put_verified(reserved.parent_path(), "qa", fixture.product); });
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
            unsafe.files.emplace(name, fixture.product.files.begin()->second);
            Assert::ExpectException<std::invalid_argument>(
                [&] { artifact::put_verified(fixture.store, "qa", unsafe); });
            Assert::IsFalse(fs::exists(fixture.store));
        }
    }
};
} // namespace tests
