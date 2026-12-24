#include <CppUnitTest.h>
#include <application/publication_metadata.hpp>
#include <application/publication_planning.hpp>
#include <application/publication_policy.hpp>
#include <language/definition_binding.hpp>
#include <stdexcept>
#include <test_support/artifacts_test/archive_fixture.hpp>
#include <test_support/result_test/assertions.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
TEST_CLASS(ArtifactStoreTests)
{
  public:
    TEST_METHOD(ResolvesOnlyStoresReferencedByTheSelectedWorkflow)
    {
        Fixture fixture;
        const auto file = dh::testing::expect_value(dh::parse(R"(format 1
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
)"));
        constexpr dh::Capability capabilities[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage};
        const dh::EngineAdapter adapters[]{{"studio", capabilities}};
        const auto selected =
            dh::testing::expect_value(dh::plan(file, "drop", adapters, dh::HostTarget::Windows));
        const auto both =
            dh::testing::expect_value(dh::plan(file, "both", adapters, dh::HostTarget::Windows));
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
        const auto destinations = dh::testing::expect_value(resolve(&selected));
        Assert::AreEqual(size_t{1}, destinations.directories.size());
        const auto expected = fs::canonical(fixture.root) / "drops" / "qa";
        Assert::AreEqual(expected.c_str(), destinations.directories.at("qa").c_str());
        Assert::IsTrue(dh::testing::expect_value(resolve(&selected, true)) == destinations);
        dh::testing::expect_failure(resolve(&both, true));

        set_profile(R"("read","publish")", false);
        Assert::IsTrue(dh::testing::expect_value(resolve(&selected)) == destinations);
        dh::testing::expect_failure(resolve(&selected, true));

        set_profile(R"("read","write_scratch","publish")", true);
        Assert::IsTrue(dh::testing::expect_value(resolve(&selected)) == destinations);
        dh::testing::expect_failure(resolve(&both));
        dh::testing::expect_failure(resolve(nullptr));
        Assert::IsFalse(fs::exists(fixture.root / "drops"));
    }

    TEST_METHOD(PlansExplicitArchivePublication)
    {
        const auto file = dh::testing::expect_value(dh::parse(R"(format 2
engine studio { project = "Game" scenes = { harbor = "/Game/Maps/Harbor" } }
store qa { provider = directory path = "drops" transfer = copy latest = true }
pipeline drop {
    package { scenes = [@harbor] strict = true archive = zip }
    publish { to = @qa archive = zip }
}
)"));
        constexpr dh::Capability capabilities[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage};
        const dh::EngineAdapter adapters[]{{"studio", capabilities}};
        const auto selected =
            dh::testing::expect_value(dh::plan(file, "drop", adapters, dh::HostTarget::Windows));
        Assert::AreEqual(size_t{1}, selected.steps().back().publish->package_step);
    }

    TEST_METHOD(HttpMetadataKeepsPublicTypesAndUsesTheVerifiedBuild)
    {
        const auto file = dh::testing::expect_value(dh::parse(R"(format 2
engine unreal { project = "Harbor.uproject" }
parameter build_number { type = integer default = 42 }
store studio { provider = http endpoint = "https://studio.example/drops" method = post file_field = "asset"
               body = { name = "Harbor \"å¤œ\"" build = $build_number ready = true
                        project = $project platform = $platform configuration = $configuration } }
pipeline build_only { build }
)"));
        const auto &body = file.stores.at("studio").http->body;
        auto manifest = test_manifest({});
        const auto development = dh::testing::expect_value(dh::production::http_metadata(body, manifest));
        Assert::IsTrue(development == R"({"build":42,"configuration":"Development","name":"Harbor \"å¤œ\"",)"
                                      R"("platform":"Win64","project":"Harbor","ready":true})");
        manifest.origin.build->configuration = dh::build::BuildConfiguration::Shipping;
        Assert::IsTrue(dh::testing::expect_value(dh::production::http_metadata(body, manifest))
                           .find("\"configuration\":\"Shipping\"") != std::string::npos);
    }
};
TEST_CLASS(WorkflowPublicationTests)
{
  public:
    TEST_METHOD(UgsBundleBindsTheWindowsDevelopmentEditorBuild)
    {
        const auto file = dh::testing::expect_value(dh::parse(R"(format 2
engine unreal { project = "HarborGame/HarborGame.uproject" }
pipeline artists { build { role = editor configuration = development } editor_bundle { format = ugs } }
)"));
        constexpr dh::Capability capabilities[]{dh::Capability::Compilation, dh::Capability::EditorBuild};
        const dh::EngineAdapter adapter{"unreal", capabilities};
        const dh::PlanningOptions options{
            .qualify_build =
                [](const auto &spec, const auto &) {
                    return dh::Result<std::string>::success(
                        spec.role == dh::build::BuildRole::Editor ? "HarborEditor" : "HarborGame");
                },
            .inspect_editor_source =
                [] {
                    return dh::Result<dh::EditorSourceStamp>::success(
                        dh::EditorSourceStamp::from_summary(8, 6));
                },
            .policy = dh::production::planning::policy};
        const auto plan = dh::testing::expect_value(
            dh::plan(file, "artists", std::span(&adapter, 1), dh::HostTarget::Windows, options));
        const auto &bundle = plan.steps()[1].editor_bundle.value();
        Assert::AreEqual(size_t{1}, bundle.build_step);
        Assert::IsTrue(bundle.name == "HarborGame-Editor" && bundle.game_target == "HarborGame");
        Assert::IsTrue(plan.steps().front().build->editor_code_changelist == 6);
        Assert::IsTrue(bundle.source->stream_change() == 8 && bundle.source->code_change() == 6);
        Assert::IsNull(bundle.full_source());
        dh::testing::expect_value(
            dh::validate_bindings(file, dh::HostTarget::Windows, dh::production::planning::policy));

        auto wrong = file;
        wrong.pipelines.at("artists").steps.front().build.role->value = dh::build::BuildRole::Game;
        dh::testing::expect_failure(
            dh::validate_bindings(wrong, dh::HostTarget::Windows, dh::production::planning::policy));
        wrong.pipelines.at("artists").steps.erase(wrong.pipelines.at("artists").steps.begin());
        dh::testing::expect_failure(
            dh::validate_bindings(wrong, dh::HostTarget::Windows, dh::production::planning::policy));
    }

    TEST_METHOD(HttpPublicationBindsEachArchiveProducer)
    {
        const auto definition = dh::testing::expect_value(dh::parse(R"(format 2
engine studio { project = "Harbor.uproject" scenes = { harbor = "/Game/Maps/Harbor" } }
store studio_api { provider = http endpoint = "https://studio.example/upload" method = put }
pipeline drops {
    package { name = "first" scenes = [@harbor] strict = true archive = zip }
    publish { to = @studio_api archive = zip }
    package { scenes = [@harbor] strict = true configuration = shipping archive = zip }
    publish { to = @studio_api archive = zip }
}
)"));
        constexpr dh::Capability capabilities[]{
            dh::Capability::Packaging, dh::Capability::PackageSceneSelection, dh::Capability::StrictPackage};
        const dh::EngineAdapter adapter{"studio", capabilities};
        const dh::PlanningOptions options{
            .qualify_build = [](const auto &,
                                const auto &) { return dh::Result<std::string>::success("Harbor"); },
            .policy = dh::production::planning::policy};
        const auto plan = dh::testing::expect_value(
            dh::plan(definition, "drops", std::span(&adapter, 1), dh::HostTarget::Windows, options));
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
