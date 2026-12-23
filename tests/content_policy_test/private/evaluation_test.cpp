#include <CppUnitTest.h>
#include <content_policy/evaluation.hpp>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
using namespace dh::content;

TEST_CLASS(ContentPolicyTests)
{
  public:
    TEST_METHOD(RejectsUnknownFindingKind)
    {
        const auto result = finding_kind_name(static_cast<FindingKind>(99));
        const auto *error = result.error_if();
        Assert::IsNotNull(error);
        Assert::IsTrue(error->code == dh::ErrorCode::InvalidState);
        Assert::AreEqual(std::string("Unknown content finding kind"), error->message);
    }

    TEST_METHOD(CanonicalPathsPreserveExactAndDirectoryRules)
    {
        const auto result =
            normalize_policy({.restricted_content = Severity::Report,
                              .restricted_paths = {"/GAME/Prototype/", "/Plugin/Private"},
                              .allowed_paths = {"/Game/Prototype/Keep/", "/Game/Prototype/Shared"}});
        const auto *value = result.value_if();
        Assert::IsNotNull(value);
        const auto &policy = *value;
        Assert::IsTrue(policy.editor_content == Severity::Ignore);
        Assert::IsTrue(policy.restricted_paths ==
                       std::vector<std::string>{"/game/prototype/", "/plugin/private"});
        Assert::IsTrue(policy.allowed_paths ==
                       std::vector<std::string>{"/game/prototype/keep/", "/game/prototype/shared"});
    }

    TEST_METHOD(DetectionAppliesScopedExceptionsAndKeepsIndependentFindings)
    {
        const auto result = normalize_policy({.editor_content = Severity::Block,
                                              .restricted_content = Severity::Report,
                                              .restricted_paths = {"/ENGINE/BasicShapes/", "/Game/Private"},
                                              .allowed_paths = {"/Engine/BasicShapes/Cube"}});
        const auto *value = result.value_if();
        Assert::IsNotNull(value);
        const auto &policy = *value;
        constexpr EditorRule rules[]{{"/engine/basicshapes/", "Prototype geometry"}};
        const auto cube = detect(policy, "/Engine/BasicShapes/CUBE", rules);
        Assert::IsTrue(cube.size() == 1 && cube[0].kind == FindingKind::EditorContent &&
                       cube[0].severity == Severity::Block && cube[0].reason == "Prototype geometry");
        const auto sphere = detect(policy, "/engine/basicshapes/sphere", rules);
        Assert::IsTrue(sphere.size() == 2 && sphere[1].kind == FindingKind::RestrictedContent &&
                       sphere[1].severity == Severity::Report && sphere[1].path == "/engine/basicshapes/");
        Assert::IsTrue(detect(policy, "/Engine/BasicShapesExtra/Sphere", rules).empty());
        Assert::IsTrue(detect(policy, "/Game/PrivateAsset", rules).empty());
        Assert::IsTrue(detect(policy, "/Game/Private", rules).size() == 1);
        Assert::IsTrue(detect(Policy{}, "/Engine/BasicShapes/Cube", rules).empty());
    }

    TEST_METHOD(BlockingWinsOverReportAndIgnoreExplainsNothing)
    {
        const Finding warning{FindingKind::EditorContent, Severity::Report, {}, {}};
        const Finding block{FindingKind::RestrictedContent, Severity::Block, {}, {}};
        Assert::IsTrue(decision({}) == Severity::Ignore);
        const Finding reports[]{warning, warning};
        Assert::IsTrue(decision(reports) == Severity::Report);
        const Finding mixed[]{warning, block, warning};
        Assert::IsTrue(decision(mixed) == Severity::Block);
    }

    TEST_METHOD(UnlistedMapsCanBeTheOnlyActiveRule)
    {
        auto result = normalize_policy({.unlisted_maps = Severity::Block});
        const auto *value = result.value_if();
        Assert::IsNotNull(value);
        Assert::IsTrue(value->unlisted_maps == Severity::Block);
        const auto rejected = normalize_policy({.unlisted_maps = Severity::Ignore});
        const auto *error = rejected.error_if();
        Assert::IsNotNull(error);
        Assert::IsTrue(error->code == dh::ErrorCode::InvalidInput);
        Assert::AreEqual(std::string("content_policy requires at least one report or block rule"),
                         error->message);
    }

    TEST_METHOD(ExceptionsCannotEscapeOrCancelRestrictions)
    {
        for (const auto *path : {"/Game/Prototype2/Shared", "/Game/Prototype/", "/Game/", "/Game/Prototype"})
        {
            const auto result = normalize_policy(
                {.restricted_content = Severity::Block,
                 .restricted_paths = {"/Game/Prototype/"},
                 .allowed_paths = {path}},
                [](const Issue &issue) {
                    Assert::IsTrue(issue.field == PolicyField::AllowedPaths && issue.path_index == 0);
                    return dh::Error{dh::ErrorCode::InvalidInput, std::string(issue.message)};
                });
            const auto *error = result.error_if();
            Assert::IsNotNull(error);
            Assert::AreEqual(std::string("allowed path must be strictly within a restricted directory"),
                             error->message);
        }
    }

    TEST_METHOD(UnsafeOrAmbiguousRulesAreRejected)
    {
        for (const auto *path :
             {"Game/Asset", "/Game", "/Game/../Asset", "/Game//Asset", "/Game/Asset.Asset", "/Game/Asset*",
              "/Game/Asset With Space", "/Game/Asset:Subobject", "D:/Game/Asset", "/Game\\Asset"})
        {
            const auto result =
                normalize_policy({.restricted_content = Severity::Block, .restricted_paths = {path}});
            const auto *error = result.error_if();
            Assert::IsNotNull(error);
            Assert::IsTrue(error->code == dh::ErrorCode::InvalidInput);
            Assert::AreEqual(std::string("expected an absolute Unreal virtual package or directory path"),
                             error->message);
        }

        for (const auto *path : {"/GAME/Prototype/", "/Game/Prototype/Asset"})
        {
            const auto result = normalize_policy(
                {.restricted_content = Severity::Report, .restricted_paths = {"/Game/Prototype/", path}},
                [](const Issue &issue) {
                    Assert::IsTrue(issue.path_index == 1);
                    return dh::Error{dh::ErrorCode::InvalidInput, std::string(issue.message)};
                });
            const auto *error = result.error_if();
            Assert::IsNotNull(error);
            Assert::IsTrue(error->code == dh::ErrorCode::InvalidInput);
        }
    }
};
} // namespace tests