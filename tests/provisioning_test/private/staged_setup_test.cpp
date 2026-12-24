#include "worker_support.hpp"
#include <array>
#include <future>
#include <platform_contracts/process.hpp>
#include <test_support/result_test/assertions.hpp>
#include <thread>

namespace tests
{
namespace
{
struct Member
{
    std::string_view name;
    std::string_view data;
    char type = '0';
};

void tar(const fs::path &path, std::initializer_list<Member> members)
{
    constexpr size_t block_size = 512;
    std::ofstream archive(path, std::ios::binary);
    const std::array<char, block_size> padding{};
    for (const auto &[name, data, type] : members)
    {
        std::array<char, block_size> header{};
        std::ranges::copy(name, header.begin());
        std::snprintf(header.data() + 124, 12, "%011llo", static_cast<unsigned long long>(data.size()));
        std::fill_n(header.data() + 148, 8, ' ');
        header[156] = type;
        std::copy_n("ustar", 6, header.data() + 257);
        std::copy_n("00", 2, header.data() + 263);
        unsigned checksum = 0;
        for (const auto byte : header)
        {
            checksum += static_cast<unsigned char>(byte);
        }

        std::snprintf(header.data() + 148, 7, "%06o", checksum);
        archive.write(header.data(), header.size());
        archive.write(data.data(), static_cast<std::streamsize>(data.size()));
        const auto gap = (block_size - data.size() % block_size) % block_size;
        archive.write(padding.data(), static_cast<std::streamsize>(gap));
    }

    archive.write(padding.data(), padding.size());
    archive.write(padding.data(), padding.size());
    archive.close();
    Assert::IsTrue(static_cast<bool>(archive));
}

prep::Grants pinned_archive(const fs::path &path)
{
    return {{sdk,
             {version,
              prep::ManagedArchive{path, dh::testing::expect_value(dh::artifacts::measure(path)).sha256}}}};
}

} // namespace

TEST_CLASS(StagedProvisioningTests)
{
  public:
    TEST_METHOD(ChildActivationRequiresFreshMatchingReadiness)
    {
        const Worker worker;
        const dh::DependencyInspection ready{
            sdk,
            env::inspect(env::VersionConstraint::exact({1, 2, 3}),
                         {env::ObservationState::present, env::Version{1, 2, 3}, "fixture"}),
            false};
        const std::array planned{dh::PlannedDependency{ready, dh::DependencyDisposition::Reused}};
        const std::array verified{ready};
        const auto root = [&] { return dh::Result<std::filesystem::path>::success(worker.target); };
        dh::platform::ProcessContext child;
        const auto parent = dh::platform::environment_value("DARKHEPHY_SDK_FIXTURE");
        Assert::IsTrue(prep::activate_dependencies(planned, verified, {}, root, child).has_value());
        const auto installation = dh::dependency_installation(worker.target, sdk);
        Assert::IsTrue(installation.value_if() &&
                       child.environment.at("DARKHEPHY_SDK_FIXTURE") == *installation.value_if());
        const auto current = dh::platform::environment_value("DARKHEPHY_SDK_FIXTURE");
        Assert::IsTrue(parent.value_if() && current.value_if() && *current.value_if() == *parent.value_if());

        auto changed = verified;
        changed.front().inspection.required = env::VersionConstraint::exact({2, 0});
        const auto mismatch = prep::activate_dependencies(planned, changed, {}, root, child);
        Assert::IsTrue(mismatch.error_if() && mismatch.error_if()->code == dh::ErrorCode::InvalidState);
    }

    TEST_METHOD(FailedActivationLeavesChildEnvironmentWithoutPartialGrants)
    {
        auto ready =
            dh::DependencyInspection{sdk, env::inspect({}, {env::ObservationState::present, {}, {}}), false};
        auto unavailable = ready;
        unavailable.id.name = "missing";
        unavailable.inspection = env::inspect({}, {env::ObservationState::missing, {}, "fixture missing"});
        const std::array requirements{dh::PlannedDependency{ready, dh::DependencyDisposition::Reused},
                                      dh::PlannedDependency{unavailable, dh::DependencyDisposition::Blocked}};
        const std::array verified{ready, unavailable};
        const auto root = [] { return dh::Result<std::filesystem::path>::success(); };
        dh::platform::ProcessContext child;
        const auto failed = prep::activate_dependencies(requirements, verified, {}, root, child);
        Assert::IsTrue(failed.error_if() && failed.error_if()->code == dh::ErrorCode::Unavailable);
        Assert::IsTrue(child.environment.empty());
    }

    TEST_METHOD(InventoryReportsMissingInputAsIoFailure)
    {
        const Worker worker;
        const auto result = prep::detail::inventory(worker.source / "missing", false);
        Assert::IsTrue(result.error_if() && result.error_if()->code == dh::ErrorCode::IoFailure);
        Assert::IsTrue(result.error_if()->message.find("Cannot pin provisioning directory") !=
                       std::string::npos);
    }

    TEST_METHOD(RequiresExplicitInstallerGrantAndConfinesRealInstaller)
    {
        require_standard_installer_worker();

        const Worker worker;
        const auto legacy = worker.staged();
        const auto path = worker.source / "test installer.exe";
        fs::copy_file(fixture_binary(), path);
        const auto grants = pinned_installer(path);
        const auto action = worker.preview(grants);
        fails_with(prep::Failure::Denied, prep::prepare(action, worker.target, legacy));
        fails_with(prep::Failure::Denied, prep::prepare(action, worker.target, {}));

        Assert::IsTrue(completed(prep::prepare(action, worker.target, grants), prep::Outcome::Installed));
        Assert::IsTrue(completed(prep::prepare(action, worker.target, grants), prep::Outcome::Reused));

        Assert::IsFalse(fs::exists(worker.directory / "unexpected-write.txt"));
        Assert::IsTrue(dh::observe_custom_requirement(worker.target, sdk).version == version);
    }

    TEST_METHOD(InstallerFailureLeavesFinalPathAbsentAndRecovers)
    {
        require_standard_installer_worker();

        const Worker worker;
        const auto path = worker.source / "test installer.exe";
        fs::copy_file(fixture_binary(), path);
        const auto grants = pinned_installer(path);
        const auto action = worker.preview(grants);
        write(worker.directory / "fail-installer", "");
        fails_with(prep::Failure::Unavailable, prep::prepare(action, worker.target, grants));
        Assert::IsFalse(fs::exists(action.destination));
        fs::remove(worker.directory / "fail-installer");
        Assert::IsTrue(completed(prep::prepare(action, worker.target, grants), prep::Outcome::Installed));
    }

    TEST_METHOD(CancellationReapsInstallerAndRecoversItsPartialOutput)
    {
        require_standard_installer_worker();

        const Worker worker;
        const auto path = worker.source / "test installer.exe";
        fs::copy_file(fixture_binary(), path);
        const auto grants = pinned_installer(path);
        const auto action = worker.preview(grants);
        write(worker.directory / "hold-installer", "");
        std::promise<prep::Failure> result;
        auto cancelled = result.get_future();
        std::jthread running([&](std::stop_token stop) {
            bool acknowledged = false;
            const auto outcome = prep::prepare(action, worker.target, grants, [&] {
                return stop.stop_requested() && !std::exchange(acknowledged, true);
            });
            if (const auto *error = outcome.error_if())
            {
                result.set_value(prep::preparation_failure(error->code));
            }
            else
            {
                result.set_exception(
                    std::make_exception_ptr(std::logic_error("Preparation unexpectedly succeeded")));
            }
        });
        wait_for_file(workspace(action) / "io/installation/include/fixture.h");
        running.request_stop();
        running.join();
        Assert::IsTrue(cancelled.get() == prep::Failure::Cancelled);
        Assert::IsFalse(fs::exists(action.destination));
        fs::remove(worker.directory / "hold-installer");
        Assert::IsTrue(completed(prep::prepare(action, worker.target, grants), prep::Outcome::Installed));
        Assert::IsFalse(fs::exists(workspace(action)));
    }

    TEST_METHOD(ActivatesLegacyStagedGrantAndReusesVerifiedSdk)
    {
        const Worker worker;
        const auto grants = worker.staged();
        const auto action = worker.preview(grants);
        Assert::IsFalse(fs::exists(action.destination));
        Assert::IsTrue(completed(prep::prepare(action, worker.target, grants), prep::Outcome::Installed));
        const auto observed = dh::observe_custom_requirement(worker.target, sdk);
        Assert::IsTrue(env::inspect(env::VersionConstraint::exact(version), observed).state ==
                       env::InspectionState::satisfied);
        Assert::IsTrue(completed(prep::prepare(action, worker.target, grants), prep::Outcome::Reused));
    }

    TEST_METHOD(RevalidatesTheGrantAndStagedBytesBeforeWriting)
    {
        const Worker worker;
        const auto grants = worker.staged();
        const auto action = worker.preview(grants);
        Assert::IsFalse(prep::prepare(action, worker.target, {}).has_value());
        write(action.source / "include" / "fixture.h", "#define FIXTURE 2\n");
        Assert::IsFalse(prep::prepare(action, worker.target, grants).has_value());
        Assert::IsFalse(fs::exists(action.destination));
    }

    TEST_METHOD(LeavesUnknownInstallationsInPlace)
    {
        const Worker worker;
        const auto grants = worker.staged();
        const auto action = worker.preview(grants);
        write(action.destination / "include" / "existing.h", "existing");
        write(action.destination / "version.txt", "3.2\n");
        Assert::IsFalse(prep::prepare(action, worker.target, grants).has_value());
        Assert::IsTrue(fs::exists(action.destination / "include" / "existing.h"));
    }

    TEST_METHOD(ExtractsPinnedArchiveAndRejectsTamperedContent)
    {
        const Worker worker;
        const auto path = worker.source / "fixture.tar";
        tar(path, {{"include/fixture.h", "#define FIXTURE 1\n"}, {"version.txt", "3.2\n"}});
        const auto grants = pinned_archive(path);
        const auto action = worker.preview(grants);
        Assert::IsFalse(fs::exists(action.destination.parent_path()));
        Assert::IsTrue(completed(prep::prepare(action, worker.target, grants), prep::Outcome::Installed));
        Assert::IsTrue(completed(prep::prepare(action, worker.target, grants), prep::Outcome::Reused));
        write(action.destination / "include" / "fixture.h", "tampered");
        fails_with(prep::Failure::Conflict, prep::prepare(action, worker.target, grants));
        tar(path, {{"include/fixture.h", "#define FIXTURE 2\n"}, {"version.txt", "3.2\n"}});
        fails_with(prep::Failure::Integrity, prep::prepare(action, worker.target, grants));
    }

    TEST_METHOD(BlocksEscapingAndLinkedArchivesReadOnly)
    {
        const Worker worker;
        const auto path = worker.source / "fixture.tar";
        for (const Member &bad :
             {Member{"../escape.txt", "no"}, Member{"/escape.txt", "no"}, Member{"D:/escape.txt", "no"},
              Member{"include/stream:ads", "no"}, Member{"include/CON", "no"}, Member{"lib/symlink", {}, '2'},
              Member{"lib/hardlink", {}, '1'}, Member{"lib/device", {}, '3'}})
        {
            tar(path, {{"version.txt", "3.2\n"}, bad});
            const auto result = prep::preview(sdk, env::VersionConstraint::exact(version), worker.target,
                                              pinned_archive(path));
            Assert::IsTrue(std::holds_alternative<prep::Unavailable>(result));
            Assert::IsTrue(fs::is_empty(worker.target));
        }

        tar(path, {{"Include/a", "one"}, {"include/b", "two"}});
        const auto collision =
            prep::preview(sdk, env::VersionConstraint::exact(version), worker.target, pinned_archive(path));
        Assert::IsTrue(std::holds_alternative<prep::Unavailable>(collision));
    }

    TEST_METHOD(RejectsUninspectableArchiveOutputAndCanRetry)
    {
        const Worker worker;
        const auto path = worker.source / "fixture.tar";
        tar(path, {{"include/fixture.h", "fixture"}, {"version.txt", "9\n"}});
        const auto bad = pinned_archive(path);
        const auto action = worker.preview(bad);
        fails_with(prep::Failure::Integrity, prep::prepare(action, worker.target, bad));
        Assert::IsFalse(fs::exists(action.destination));
        tar(path, {{"include/fixture.h", "fixture"}, {"version.txt", "3.2\n"}});
        const auto good = pinned_archive(path);
        Assert::IsTrue(
            completed(prep::prepare(worker.preview(good), worker.target, good), prep::Outcome::Installed));
    }

    TEST_METHOD(ConcurrentPreparationsCommitOneVerifiedInstallation)
    {
        const Worker worker;
        const auto grants = worker.staged();
        const auto action = worker.preview(grants);
        std::promise<void> go;
        const auto start = go.get_future().share();
        const auto activate = [&] {
            start.wait();
            return dh::testing::expect_value(prep::prepare(action, worker.target, grants));
        };
        auto one = std::async(std::launch::async, activate);
        auto two = std::async(std::launch::async, activate);
        go.set_value();
        const auto first = one.get();
        const auto second = two.get();
        Assert::IsTrue(first != second);
    }

    TEST_METHOD(RejectsHardLinksAndPreservesAnUnownedWorkspace)
    {
        const Worker worker;
        const auto grants = worker.staged();
        const auto action = worker.preview(grants);
        const auto source = action.source / "include" / "fixture.h";
        const auto other = action.source / "linked.h";
        fs::create_hard_link(source, other);
        Assert::IsTrue(std::holds_alternative<prep::Unavailable>(
            prep::preview(sdk, env::VersionConstraint::exact(version), worker.target, grants)));
        fs::remove(other);
        write(workspace(action) / "unknown.txt", "keep");
        fails_with(prep::Failure::Conflict, prep::prepare(action, worker.target, grants));
        Assert::IsTrue(fs::exists(workspace(action) / "unknown.txt"));
    }

    TEST_METHOD(PreparesAToolInTheExistingWorkerLayout)
    {
        const Worker worker;
        const env::RequirementId tool{env::RequirementKind::tool, "fixture"};
        const auto source = dh::testing::expect_value(dh::dependency_installation(worker.source, tool));
        write(source / "version.txt", "3.2\n");
        fs::create_directory(source / "bin");
        Assert::IsTrue(
            dh::artifacts::copy_verified_file(fixture_binary(), source / "bin" / "tool.exe", {}).has_value());
        const prep::Grants grants{{tool, {version, prep::StagedDirectory{worker.source}}}};
        const auto result =
            prep::preview(tool, env::VersionConstraint::exact(version), worker.target, grants);
        if (const auto *failure = std::get_if<prep::Unavailable>(&result))
        {
            Assert::Fail(std::wstring(failure->reason.begin(), failure->reason.end()).c_str());
        }

        const auto &action = std::get<prep::Action>(result);
        Assert::IsTrue(completed(prep::prepare(action, worker.target, grants), prep::Outcome::Installed));
        Assert::IsTrue(dh::observe_custom_requirement(worker.target, tool).version == version);
    }
};
} // namespace tests
