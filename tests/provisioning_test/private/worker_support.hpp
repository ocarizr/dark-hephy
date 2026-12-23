#pragma once
#include <result/throwing_boundary.hpp>

#include "setup_internals.hpp"
#include <CppUnitTest.h>
#include <artifacts/publication_compatibility.hpp>
#include <chrono>
#include <environment/dependency_inspection.hpp>
#include <fstream>
#include <platform_contracts/legacy/paths.hpp>
#include <utility>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;
namespace prep = dh::provisioning;
namespace env = dh::environment;

namespace tests
{
inline const env::RequirementId sdk{env::RequirementKind::sdk, "fixture"};
constexpr env::Version version{3, 2};

inline void write(const fs::path &path, std::string_view text)
{
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file << text;
    Assert::IsTrue(static_cast<bool>(file));
}

fs::path fixture_binary(const fs::path &filename = "provisioning_fixture.exe");

inline prep::Grants pinned_installer(const fs::path &path)
{
    return {{sdk, {version, prep::UnattendedInstaller{path, dh::artifacts::measure(path).sha256}}}};
}

inline void fails_with(prep::Failure expected, const dh::Result<prep::Outcome> &result)
{
    Assert::IsTrue(result.error_if() && prep::preparation_failure(result.error_if()->code) == expected);
}

inline bool completed(const dh::Result<prep::Outcome> &result, prep::Outcome expected)
{
    return result.value_if() && *result.value_if() == expected;
}

template <typename Function> void fails_with(prep::Failure expected, Function operation)
{
    try
    {
        operation();
        Assert::Fail(L"Expected provisioning to fail");
    }
    catch (const prep::Error &error)
    {
        Assert::IsTrue(
            error.failure == expected,
            std::wstring(error.what(), error.what() + std::char_traits<char>::length(error.what())).c_str());
    }
}

void require_standard_installer_worker();
void wait_for_file(const fs::path &file);

inline fs::path workspace(const prep::Action &action)
{
    return action.destination.parent_path() / ".darkhephy-prepare-id-fixture.stage";
}

struct Worker
{
    fs::path directory = fs::temp_directory_path() / L"Dark Hephy provisioning fixture" /
                         std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count());
    fs::path source = directory / L"operator staging";
    fs::path target = directory / L"worker dependencies";

    Worker()
    {
        fs::create_directories(source);
        fs::create_directories(target);
    }

    ~Worker()
    {
        std::error_code ignored;
        fs::remove_all(directory, ignored);
    }

    prep::Grants staged() const
    {
        const auto payload = dh::legacy::value_or_throw(dh::dependency_installation(source, sdk));
        write(payload / "include" / "fixture.h", "#define FIXTURE 1\n");
        write(payload / "version.txt", "3.2\n");
        return {{sdk, {version, prep::StagedDirectory{source}}}};
    }

    prep::Action preview(const prep::Grants &grants) const
    {
        auto result = prep::preview(sdk, env::VersionConstraint::exact(version), target, grants);
        if (const auto *failure = std::get_if<prep::Unavailable>(&result))
        {
            Assert::Fail(std::wstring(failure->reason.begin(), failure->reason.end()).c_str());
        }

        return std::get<prep::Action>(std::move(result));
    }
};

} // namespace tests
