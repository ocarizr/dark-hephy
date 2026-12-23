#include <CppUnitTest.h>
#include <array>
#include <build_specification/legacy/build.hpp>
#include <models/json_fields.hpp>
#include <test_support/result_test/assertions.hpp>
#include <type_traits>
#include <utility>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace tests
{
namespace
{
using dh::HostTarget;
using namespace dh::build;

constexpr std::array native_pairs{
    std::pair{HostTarget::Windows, TargetPlatform::Windows},
    std::pair{HostTarget::Linux, TargetPlatform::Linux},
    std::pair{HostTarget::MacOS, TargetPlatform::MacOS},
};
constexpr std::array role_names{
    std::pair{BuildRole::Game, std::string_view{"game"}},
    std::pair{BuildRole::Editor, std::string_view{"editor"}},
    std::pair{BuildRole::Client, std::string_view{"client"}},
    std::pair{BuildRole::Server, std::string_view{"server"}},
    std::pair{BuildRole::Program, std::string_view{"program"}},
};
constexpr std::array configuration_names{
    std::pair{BuildConfiguration::Debug, std::string_view{"debug"}},
    std::pair{BuildConfiguration::DebugGame, std::string_view{"debuggame"}},
    std::pair{BuildConfiguration::Development, std::string_view{"development"}},
    std::pair{BuildConfiguration::Test, std::string_view{"test"}},
    std::pair{BuildConfiguration::Shipping, std::string_view{"shipping"}},
};
constexpr std::array platform_names{
    std::pair{TargetPlatform::Windows, std::string_view{"windows"}},
    std::pair{TargetPlatform::Linux, std::string_view{"linux"}},
    std::pair{TargetPlatform::MacOS, std::string_view{"macos"}},
};
static_assert(!std::is_convertible_v<HostTarget, TargetPlatform>);
} // namespace

using dh::testing::expect_failure;
using dh::testing::expect_value;

TEST_CLASS(BuildTests)
{
  public:
    TEST_METHOD(ReportsInvalidOperationBeforeHostOrOptions)
    {
        const auto result =
            resolve(static_cast<BuildOperation>(99), {.target = "bad-name"}, static_cast<HostTarget>(99));
        Assert::IsTrue(!result.has_value());
        const auto *error = result.error_if();
        Assert::IsNotNull(error);
        Assert::IsTrue(error->code == dh::ErrorCode::InvalidInput);
        Assert::AreEqual(std::string("Unknown build operation"), error->message);
    }

    TEST_METHOD(ReadsModelMetadataAndDistinguishesMissingFromInvalid)
    {
        const auto fields = expect_value(dh::json::json_fields(R"({"count":7,"label":"valid","bad":"7"})"));
        Assert::IsTrue(expect_value(dh::json::unsigned_field(fields, "count", "Invalid number")) == 7);
        Assert::IsTrue(expect_value(dh::json::require_string_field(fields, "label", "Missing ")) == "valid");
        const auto missing = dh::json::unsigned_field(fields, "absent", "Invalid number");
        const auto *error = missing.error_if();
        Assert::IsNotNull(error);
        Assert::IsTrue(error->code == dh::ErrorCode::NotFound);
        expect_failure(dh::json::unsigned_field(fields, "bad", "Invalid number"), "Invalid number");
        expect_failure(dh::json::json_fields(R"({"count":7,"count":8})"),
                       "Invalid or unsupported Unreal JSON metadata");
    }

    TEST_METHOD(OmittedValuesUseGameDevelopmentAndTheSuppliedHost)
    {
        for (const auto &[host, platform] : native_pairs)
        {
            for (const auto operation : {BuildOperation::Build, BuildOperation::Package})
            {
                const BuildSpecification expected{operation, BuildRole::Game, BuildConfiguration::Development,
                                                  platform};
                Assert::IsTrue(expect_value(resolve(operation, {}, host)) == expected);
            }
        }
    }

    TEST_METHOD(ExplicitChoicesSurviveAllSupportedRoleAndConfigurationPairs)
    {
        for (const auto &role : role_names)
        {
            for (const auto &configuration : configuration_names)
            {
                const BuildOptions options{role.first, configuration.first, TargetPlatform::Linux};
                const auto build = [&] { return resolve(BuildOperation::Build, options, HostTarget::Linux); };
                const auto package = [&] {
                    return resolve(BuildOperation::Package, options, HostTarget::Linux);
                };
                if (role.first == BuildRole::Editor || role.first == BuildRole::Program)
                {
                    expect_failure(package());
                }
                else
                {
                    const BuildSpecification expected{BuildOperation::Package, role.first,
                                                      configuration.first, TargetPlatform::Linux};
                    Assert::IsTrue(expect_value(package()) == expected);
                }

                if (role.first == BuildRole::Editor && (configuration.first == BuildConfiguration::Test ||
                                                        configuration.first == BuildConfiguration::Shipping))
                {
                    expect_failure(build());
                    continue;
                }

                const BuildSpecification expected{BuildOperation::Build, role.first, configuration.first,
                                                  TargetPlatform::Linux};
                Assert::IsTrue(expect_value(build()) == expected);
            }
        }
    }

    TEST_METHOD(IndividualOptionsDefaultIndependentlyAndResolveDeterministically)
    {
        const auto operation = BuildOperation::Build;
        const BuildOptions role_only{BuildRole::Server, {}, {}};
        const BuildSpecification server{operation, BuildRole::Server, BuildConfiguration::Development,
                                        TargetPlatform::MacOS};
        const BuildOptions config_only{{}, BuildConfiguration::DebugGame, {}};
        const BuildSpecification debug_game{operation, BuildRole::Game, BuildConfiguration::DebugGame,
                                            TargetPlatform::Linux};

        Assert::IsTrue(expect_value(resolve(operation, role_only, HostTarget::MacOS)) == server);
        Assert::IsTrue(expect_value(resolve(operation, config_only, HostTarget::Linux)) == debug_game);
        Assert::IsTrue(expect_value(resolve(operation, role_only, HostTarget::MacOS)) == server);
        Assert::IsTrue(
            expect_value(resolve(operation, {{}, {}, TargetPlatform::Windows}, HostTarget::Windows)) ==
            expect_value(resolve(operation, {}, HostTarget::Windows)));
        expect_failure(resolve(BuildOperation::Package, {BuildRole::Editor, {}, {}}, HostTarget::Windows));
    }

    TEST_METHOD(TargetNamesPreserveSpellingAndDefaultTheOtherFields)
    {
        const auto spec =
            expect_value(resolve(BuildOperation::Build, {{}, {}, {}, "Harbor_2"}, HostTarget::Windows));
        const BuildSpecification expected{BuildOperation::Build, BuildRole::Game,
                                          BuildConfiguration::Development, TargetPlatform::Windows,
                                          "Harbor_2"};
        Assert::IsTrue(spec == expected);

        for (const auto *name : {"", " Harbor", "-project", "3Harbor", "../Harbor", "Harbor.Client"})
        {
            expect_failure(resolve(BuildOperation::Build, {{}, {}, {}, name}, HostTarget::Windows));
        }
    }

    TEST_METHOD(ExplicitCrossPlatformTargetsAreRejectedForBuildAndPackage)
    {
        for (const auto &[host, native_platform] : native_pairs)
        {
            for (const auto &[platform, name] : platform_names)
            {
                if (platform == native_platform)
                {
                    continue;
                }

                for (const auto operation : {BuildOperation::Build, BuildOperation::Package})
                {
                    expect_failure(resolve(operation, {{}, {}, platform}, host));
                }
            }
        }
    }

    TEST_METHOD(UnknownHostHasNoFallbackAndInvalidEnumValuesAreRejected)
    {
        constexpr auto operation = BuildOperation::Build;
        constexpr auto host = HostTarget::Windows;
        expect_failure(resolve(operation, {}, static_cast<HostTarget>(-1)));
        expect_failure(resolve(operation, {{}, {}, TargetPlatform::Windows}, static_cast<HostTarget>(-1)));
        expect_failure(resolve(operation, {static_cast<BuildRole>(-1), {}, {}}, host));
        expect_failure(resolve(operation, {{}, static_cast<BuildConfiguration>(-1), {}}, host));
        expect_failure(resolve(operation, {{}, {}, static_cast<TargetPlatform>(-1)}, host));
        expect_failure(resolve(static_cast<BuildOperation>(-1), {}, host));
    }

    TEST_METHOD(NamesAreCanonicalLowercase)
    {
        for (const auto &[role, name] : role_names)
        {
            Assert::IsTrue(expect_value(role_name(role)) == name);
        }

        for (const auto &[configuration, name] : configuration_names)
        {
            Assert::IsTrue(expect_value(configuration_name(configuration)) == name);
        }

        for (const auto &[platform, name] : platform_names)
        {
            Assert::IsTrue(expect_value(platform_name(platform)) == name);
        }
    }
};
} // namespace tests
