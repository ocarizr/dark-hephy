#include "../src/artifacts.hpp"
#include "../src/dependency_inspection.hpp"
#include "../src/paths.hpp"
#include "../src/provisioning_detail.hpp"
#include <CppUnitTest.h>
#define NOMINMAX
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <future>
#include <thread>
#include <utility>
#include <windows.h>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;
namespace prep = dh::provisioning;
namespace env = dh::environment;

namespace
{
const env::RequirementId sdk{env::RequirementKind::sdk, "fixture"};
constexpr env::Version version{3, 2};

void write(const fs::path &path, std::string_view text)
{
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file << text;
    Assert::IsTrue(static_cast<bool>(file));
}

fs::path fixture_binary(const fs::path &filename = "provisioning_fixture.exe")
{
    static int module_anchor;
    HMODULE module{};
    Assert::IsTrue(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                          GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                      reinterpret_cast<LPCWSTR>(&module_anchor), &module) != 0);
    wchar_t path[MAX_PATH]{};
    const auto size = GetModuleFileNameW(module, path, MAX_PATH);
    Assert::IsTrue(size > 0 && size < MAX_PATH);
    return fs::path(path).parent_path() / filename;
}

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
    return {{sdk, {version, prep::ManagedArchive{path, dh::artifacts::measure(path).sha256}}}};
}

prep::Grants pinned_installer(const fs::path &path)
{
    return {{sdk, {version, prep::UnattendedInstaller{path, dh::artifacts::measure(path).sha256}}}};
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

bool worker_can_run_installer()
{
    HANDLE token{};
    Assert::IsTrue(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token) != 0);
    TOKEN_ELEVATION elevation{};
    DWORD size{};
    const auto queried = GetTokenInformation(token, TokenElevation, &elevation, sizeof elevation, &size);
    CloseHandle(token);
    Assert::IsTrue(queried != 0);
    if (elevation.TokenIsElevated)
    {
        Logger::WriteMessage(L"Installer execution fixture requires a non-elevated Windows worker.");
        return false;
    }

    return true;
}

struct Child
{
    PROCESS_INFORMATION process{};

    Child(const fs::path &program, std::wstring command)
    {
        STARTUPINFOW startup{};
        startup.cb = sizeof startup;
        Assert::IsTrue(CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE,
                                      CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process) != 0);
    }

    ~Child()
    {
        TerminateProcess(process.hProcess, 1);
        WaitForSingleObject(process.hProcess, 5'000);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
};

void wait_for_file(const fs::path &file)
{
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(8);
    while (!fs::exists(file))
    {
        Assert::IsTrue(std::chrono::steady_clock::now() < until,
                       L"Installer never reached its paused fixture");
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
}

fs::path workspace(const prep::Action &action)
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
        const auto payload = dh::dependency_installation(source, sdk);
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

constexpr auto managed_scope = prep::MachineInstallScope{
    prep::managed_install_revision, prep::MachinePlatform::Win64, prep::MachineComponent::WindowsSdk};

struct ManagedFixture
{
    fs::path destination;
    prep::MachineInstallPolicy policy;
    prep::MachineInstallAction action{};

    ManagedFixture(const fs::path &file, const fs::path &output, std::string mode) : destination(output)
    {
        constexpr auto recipe = "controlled-fixture";
        policy.recipes.emplace(
            recipe, prep::MachineInstallRecipe{managed_scope,
                                               version,
                                               {file, dh::artifacts::measure(file).sha256},
                                               {"--managed-fixture", dh::path_utf8(destination),
                                                std::move(mode), "spaces \"quote\" & %literal% \\"}});
        policy.grants.emplace(recipe, managed_scope);
        auto preview = prep::preview_machine_install(managed_scope.component,
                                                     env::VersionConstraint::exact(version), policy);
        Assert::IsTrue(std::holds_alternative<prep::MachineInstallAction>(preview));
        action = std::get<prep::MachineInstallAction>(std::move(preview));
    }

    env::Inspection probe() const
    {
        return env::inspect(action.required, dh::observe_custom_installation(destination, sdk.kind));
    }

    prep::MachineInstallResult execute(const prep::Cancellation &stop = {}) const
    {
        // Exercise the production approval, process and verification code with the standard test worker's
        // token.
        return prep::detail::execute_machine_install(
            action, [&](auto) { return probe(); },
            [&] {
                prep::detail::verify_machine_install_inputs(action, [&] { return policy; }, stop);
                return prep::detail::run_machine_installer(action.install, destination, stop);
            },
            stop);
    }
};

} // namespace

TEST_CLASS(ProvisioningTests)
{
  public:
    TEST_METHOD(ManagedProcessWaitsForChildAndIndependentlyVerifiesItsResult)
    {
        using enum prep::MachineInstallOutcome;
        const Worker worker;
        const ManagedFixture installer(fixture_binary(), worker.target, "noisy");
        Assert::IsTrue(installer.probe().state == env::InspectionState::missing);
        const auto result = installer.execute();
        Assert::IsTrue(result.outcome == Installed);
        Assert::IsTrue(result.exit_code == 0UL);
        Assert::IsTrue(result.verified && result.verified->version == version);
        Assert::IsTrue(result.diagnostics.find("controlled managed installer") != std::string::npos);
        Assert::IsTrue(result.diagnostics.find("controlled installer stderr") != std::string::npos);
        Assert::IsTrue(result.diagnostics.find("output truncated") != std::string::npos);
        Assert::IsTrue(result.diagnostics.size() <= 8250);
        Assert::IsTrue(installer.probe().state == env::InspectionState::satisfied);
        const auto marker = worker.target / "child-started";
        Assert::IsTrue(fs::remove(marker));
        Assert::IsTrue(installer.execute().outcome == Reused);
        Assert::IsFalse(fs::exists(marker));
    }

    TEST_METHOD(ManagedInstallerReceivesWindowsAndProfileFolders)
    {
        const Worker worker;
        const ManagedFixture installer(fixture_binary(), worker.target, "windows-folders");
        const auto result = installer.execute();
        const auto diagnostic = result.reason + " (exit " +
                                std::to_string(result.exit_code.value_or(ERROR_GEN_FAILURE)) + ") " +
                                result.diagnostics;
        const std::wstring message(diagnostic.begin(), diagnostic.end());
        Assert::IsTrue(result.outcome == prep::MachineInstallOutcome::Installed, message.c_str());
    }

    TEST_METHOD(ManagedInstallRejectsRevokedGrantChangedArgumentsAndModifiedPayload)
    {
        using enum prep::MachineInstallOutcome;
        const Worker worker;
        const auto payload = worker.source / "managed.exe";
        fs::copy_file(fixture_binary(), payload);
        ManagedFixture installer(payload, worker.target, "success");
        const auto recipe = installer.action.recipe;
        installer.policy.grants.clear();
        auto result = installer.execute();
        Assert::IsTrue(result.outcome == Failed && result.reason.find("grant") != std::string::npos);
        installer.policy.grants.emplace(recipe, managed_scope);
        installer.policy.recipes.at(recipe).arguments.push_back("changed argument");
        result = installer.execute();
        Assert::IsTrue(result.outcome == Failed &&
                       result.reason.find("arguments changed") != std::string::npos);
        installer.policy.recipes.at(recipe) = installer.action.install;
        std::ofstream(payload, std::ios::app).put('x');
        result = installer.execute();
        Assert::IsTrue(result.outcome == Failed &&
                       result.reason.find("payload changed") != std::string::npos);
        Assert::IsTrue(fs::is_empty(worker.target));
    }

    TEST_METHOD(ManagedLayoutChangesFailBothPreviewAndExecutionRecheck)
    {
        const Worker worker;
        const auto payload = worker.source / "managed.exe";
        fs::copy_file(fixture_binary(), payload);
        const auto package = worker.source / "package.cab";
        write(package, "package");
        ManagedFixture installer(payload, worker.target, "success");
        auto &recipe = installer.policy.recipes.at(installer.action.recipe);
        recipe.layout_sha256 = prep::detail::machine_layout_identity(worker.source);
        installer.action.install = recipe;
        const auto preview = [&] {
            return prep::preview_machine_install(managed_scope.component, installer.action.required,
                                                 installer.policy);
        };
        Assert::IsTrue(std::holds_alternative<prep::MachineInstallAction>(preview()));
        for (const auto *contents : {"different", ""})
        {
            if (*contents)
            {
                write(package, contents);
            }
            else
            {
                fs::remove(package);
            }

            const auto blocked = preview();
            Assert::IsTrue(std::get<prep::Unavailable>(blocked).failure == prep::Failure::Integrity);
            const auto result = installer.execute();
            Assert::IsTrue(result.outcome == prep::MachineInstallOutcome::Failed);
            Assert::IsTrue(result.reason.find("layout SHA-256 changed") != std::string::npos);
        }

        Assert::IsTrue(fs::is_empty(worker.target));
    }

    TEST_METHOD(SharedInstallerReprobesAnExactVersionAndNeverLaunchesAgain)
    {
        using enum prep::MachineInstallOutcome;
        const Worker worker;
        ManagedFixture installer(fixture_binary(), worker.target, "success");
        installer.action.install.layout_sha256 = std::string(64, 'a');
        auto other = installer.action.install;
        other.scope.component = prep::MachineComponent::Msvc;
        Assert::IsTrue(installer.action.install.shares_installer_with(other));
        other.arguments.push_back("--other");
        Assert::IsFalse(installer.action.install.shares_installer_with(other));
        unsigned launches = 0;
        const auto check = [&](std::optional<env::Version> detected) {
            return prep::detail::execute_machine_install(
                installer.action,
                [&](auto exact) {
                    Assert::IsTrue(exact == version);
                    const auto state =
                        detected ? env::ObservationState::present : env::ObservationState::missing;
                    return env::inspect(installer.action.required, {state, detected, {}});
                },
                [&] {
                    ++launches;
                    return prep::MachineInstallResult{Installed};
                },
                {}, true);
        };
        Assert::IsTrue(check(version).outcome == Reused);
        Assert::IsTrue(check({}).outcome == Failed);
        Assert::IsTrue(check(env::Version{99, 0, 0, 0}).outcome == Failed);
        Assert::AreEqual(0u, launches);
    }

    TEST_METHOD(ManagedInstallRequiresObservedSuccessAndReportsFailedOrRestartingExitCodes)
    {
        using enum prep::MachineInstallOutcome;
        const auto verify = [&](std::string mode, unsigned long exit, prep::MachineInstallOutcome outcome) {
            const Worker worker;
            const ManagedFixture installer(fixture_binary(), worker.target, std::move(mode));
            const auto result = installer.execute();
            Assert::IsTrue(result.exit_code == exit);
            Assert::IsTrue(result.outcome == outcome);
            Assert::IsFalse(result.reason.empty());
        };
        verify("missing", ERROR_SUCCESS, Failed);
        verify("fail", 23, Failed);
        verify("restart", ERROR_SUCCESS_REBOOT_REQUIRED, RestartRequired);
        verify("reboot_started", ERROR_SUCCESS_REBOOT_INITIATED, RestartRequired);
    }

    TEST_METHOD(ManagedInstallCancelsTheChildTreeAfterTheParentExits)
    {
        using enum prep::MachineInstallOutcome;
        const Worker worker;
        const ManagedFixture installer(fixture_binary(), worker.target, "cancel");
        const auto result = installer.execute([&] { return fs::exists(worker.target / "child-started"); });
        Assert::IsTrue(result.outcome == Cancelled);
        std::this_thread::sleep_for(std::chrono::milliseconds(3100));
        Assert::IsTrue(installer.probe().state == env::InspectionState::missing);
    }

    TEST_METHOD(ManagedAuthorityBoundaryUsesTheActualWorkerToken)
    {
        using enum prep::MachineInstallOutcome;
        const Worker worker;
        if (!prep::has_machine_install_authority())
        {
            const auto unprotected_profile = worker.source / "profile.json";
            write(unprotected_profile, R"({"schema":1})");
            fails_with(prep::Failure::Denied,
                       [&] { static_cast<void>(prep::read_machine_install_profile(unprotected_profile)); });
            const ManagedFixture installer(fixture_binary(), worker.target, "success");
            const auto result = prep::install_machine_component(
                installer.action, [&] { return installer.policy; }, [&](auto) { return installer.probe(); });
            Assert::IsTrue(result.outcome == Failed &&
                           result.reason.find("administrator") != std::string::npos);
            Assert::IsTrue(fs::is_empty(worker.target));
            return;
        }

        const auto *protected_fixture = _wgetenv(L"DARKHEPHY_MANAGED_TEST_FIXTURE");
        if (!protected_fixture)
        {
            Logger::WriteMessage(
                L"Set DARKHEPHY_MANAGED_TEST_FIXTURE on a disposable elevated Windows worker.");
            return;
        }

        const fs::path payload(protected_fixture);
        Assert::IsTrue(dh::artifacts::measure(payload).sha256 ==
                       dh::artifacts::measure(fixture_binary()).sha256);
        const ManagedFixture installer(payload, worker.target, "success");
        const auto result = prep::install_machine_component(
            installer.action, [&] { return installer.policy; }, [&](auto) { return installer.probe(); });
        Assert::IsTrue(result.outcome == Installed, dh::from_utf8(result.reason).c_str());
        Assert::IsTrue(installer.probe().state == env::InspectionState::satisfied);
    }

    TEST_METHOD(ActivatesLegacyStagedGrantAndReusesVerifiedSdk)
    {
        const Worker worker;
        const auto grants = worker.staged();
        const auto action = worker.preview(grants);
        Assert::IsFalse(fs::exists(action.destination));
        Assert::IsTrue(prep::prepare(action, worker.target, grants) == prep::Outcome::Installed);
        const auto observed = dh::observe_custom_requirement(worker.target, sdk);
        Assert::IsTrue(env::inspect(env::VersionConstraint::exact(version), observed).state ==
                       env::InspectionState::satisfied);
        Assert::IsTrue(prep::prepare(action, worker.target, grants) == prep::Outcome::Reused);
    }

    TEST_METHOD(RevalidatesTheGrantAndStagedBytesBeforeWriting)
    {
        const Worker worker;
        const auto grants = worker.staged();
        const auto action = worker.preview(grants);
        Assert::ExpectException<prep::Error>([&] { prep::prepare(action, worker.target, {}); });
        write(action.source / "include" / "fixture.h", "#define FIXTURE 2\n");
        Assert::ExpectException<prep::Error>([&] { prep::prepare(action, worker.target, grants); });
        Assert::IsFalse(fs::exists(action.destination));
    }

    TEST_METHOD(LeavesUnknownInstallationsInPlace)
    {
        const Worker worker;
        const auto grants = worker.staged();
        const auto action = worker.preview(grants);
        write(action.destination / "include" / "existing.h", "existing");
        write(action.destination / "version.txt", "3.2\n");
        Assert::ExpectException<prep::Error>([&] { prep::prepare(action, worker.target, grants); });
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
        Assert::IsTrue(prep::prepare(action, worker.target, grants) == prep::Outcome::Installed);
        Assert::IsTrue(prep::prepare(action, worker.target, grants) == prep::Outcome::Reused);
        write(action.destination / "include" / "fixture.h", "tampered");
        fails_with(prep::Failure::Conflict, [&] { prep::prepare(action, worker.target, grants); });
        tar(path, {{"include/fixture.h", "#define FIXTURE 2\n"}, {"version.txt", "3.2\n"}});
        fails_with(prep::Failure::Integrity, [&] { prep::prepare(action, worker.target, grants); });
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
        fails_with(prep::Failure::Integrity, [&] { prep::prepare(action, worker.target, bad); });
        Assert::IsFalse(fs::exists(action.destination));
        tar(path, {{"include/fixture.h", "fixture"}, {"version.txt", "3.2\n"}});
        const auto good = pinned_archive(path);
        Assert::IsTrue(prep::prepare(worker.preview(good), worker.target, good) == prep::Outcome::Installed);
    }

    TEST_METHOD(RequiresExplicitInstallerGrantAndConfinesRealInstaller)
    {
        if (!worker_can_run_installer())
        {
            return;
        }

        const Worker worker;
        const auto legacy = worker.staged();
        const auto path = worker.source / "test installer.exe";
        fs::copy_file(fixture_binary(), path);
        const auto grants = pinned_installer(path);
        const auto action = worker.preview(grants);
        fails_with(prep::Failure::Denied, [&] { prep::prepare(action, worker.target, legacy); });
        fails_with(prep::Failure::Denied, [&] { prep::prepare(action, worker.target, {}); });

        try
        {
            Assert::IsTrue(prep::prepare(action, worker.target, grants) == prep::Outcome::Installed);
            Assert::IsTrue(prep::prepare(action, worker.target, grants) == prep::Outcome::Reused);
        }
        catch (const prep::Error &error)
        {
            Assert::Fail(
                std::wstring(error.what(), error.what() + std::char_traits<char>::length(error.what()))
                    .c_str());
        }

        Assert::IsFalse(fs::exists(worker.directory / "unexpected-write.txt"));
        Assert::IsTrue(dh::observe_custom_requirement(worker.target, sdk).version == version);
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
            return prep::prepare(action, worker.target, grants);
        };
        auto one = std::async(std::launch::async, activate);
        auto two = std::async(std::launch::async, activate);
        go.set_value();
        const auto first = one.get();
        const auto second = two.get();
        Assert::IsTrue(first != second);
    }

    TEST_METHOD(InstallerFailureLeavesFinalPathAbsentAndRecovers)
    {
        if (!worker_can_run_installer())
        {
            return;
        }

        const Worker worker;
        const auto path = worker.source / "test installer.exe";
        fs::copy_file(fixture_binary(), path);
        const auto grants = pinned_installer(path);
        const auto action = worker.preview(grants);
        write(worker.directory / "fail-installer", "");
        fails_with(prep::Failure::Unavailable, [&] { prep::prepare(action, worker.target, grants); });
        Assert::IsFalse(fs::exists(action.destination));
        fs::remove(worker.directory / "fail-installer");
        Assert::IsTrue(prep::prepare(action, worker.target, grants) == prep::Outcome::Installed);
    }

    TEST_METHOD(CancellationReapsInstallerAndRecoversItsPartialOutput)
    {
        if (!worker_can_run_installer())
        {
            return;
        }

        const Worker worker;
        const auto path = worker.source / "test installer.exe";
        fs::copy_file(fixture_binary(), path);
        const auto grants = pinned_installer(path);
        const auto action = worker.preview(grants);
        write(worker.directory / "hold-installer", "");
        std::promise<prep::Failure> result;
        auto cancelled = result.get_future();
        std::jthread running([&](std::stop_token stop) {
            try
            {
                bool acknowledged = false;
                prep::prepare(action, worker.target, grants,
                              [&] { return stop.stop_requested() && !std::exchange(acknowledged, true); });
                result.set_exception(
                    std::make_exception_ptr(std::logic_error("Preparation unexpectedly succeeded")));
            }
            catch (const prep::Error &error)
            {
                result.set_value(error.failure);
            }
        });
        wait_for_file(workspace(action) / "io/installation/include/fixture.h");
        running.request_stop();
        running.join();
        Assert::IsTrue(cancelled.get() == prep::Failure::Cancelled);
        Assert::IsFalse(fs::exists(action.destination));
        fs::remove(worker.directory / "hold-installer");
        Assert::IsTrue(prep::prepare(action, worker.target, grants) == prep::Outcome::Installed);
        Assert::IsFalse(fs::exists(workspace(action)));
    }

    TEST_METHOD(IndependentProcessContentionAndAbruptExitRecoverSafely)
    {
        if (!worker_can_run_installer())
        {
            return;
        }

        const Worker worker;
        const auto program = fixture_binary("provisioning_worker_fixture.exe");
        const auto path = worker.source / "test installer.exe";
        fs::copy_file(fixture_binary(), path);
        const auto grants = pinned_installer(path);
        const auto action = worker.preview(grants);
        write(worker.directory / "hold-installer", "");
        {
            const Child interrupted(program, L"\"" + program.wstring() + L"\" --prepare-worker \"" +
                                                 worker.target.wstring() + L"\" \"" + path.wstring() + L"\"");
            wait_for_file(workspace(action) / "io/installation/include/fixture.h");
            std::promise<prep::Failure> result;
            auto cancelled = result.get_future();
            std::jthread contender([&](std::stop_token stop) {
                try
                {
                    prep::prepare(action, worker.target, grants, [stop] { return stop.stop_requested(); });
                    result.set_exception(
                        std::make_exception_ptr(std::logic_error("Contender unexpectedly succeeded")));
                }
                catch (const prep::Error &error)
                {
                    result.set_value(error.failure);
                }
            });
            Assert::IsTrue(cancelled.wait_for(std::chrono::milliseconds(150)) == std::future_status::timeout);
            contender.request_stop();
            contender.join();
            Assert::IsTrue(cancelled.get() == prep::Failure::Cancelled);
            Assert::IsFalse(fs::exists(action.destination));
        }

        fs::remove(worker.directory / "hold-installer");
        Assert::IsTrue(prep::prepare(action, worker.target, grants) == prep::Outcome::Installed);
        Assert::IsTrue(prep::prepare(action, worker.target, grants) == prep::Outcome::Reused);
        Assert::IsFalse(fs::exists(workspace(action)));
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
        fails_with(prep::Failure::Conflict, [&] { prep::prepare(action, worker.target, grants); });
        Assert::IsTrue(fs::exists(workspace(action) / "unknown.txt"));
    }

    TEST_METHOD(PreparesAToolInTheExistingWorkerLayout)
    {
        const Worker worker;
        const env::RequirementId tool{env::RequirementKind::tool, "fixture"};
        const auto source = dh::dependency_installation(worker.source, tool);
        write(source / "version.txt", "3.2\n");
        fs::create_directory(source / "bin");
        dh::artifacts::copy_verified_file(fixture_binary(), source / "bin" / "tool.exe", {});
        const prep::Grants grants{{tool, {version, prep::StagedDirectory{worker.source}}}};
        const auto result =
            prep::preview(tool, env::VersionConstraint::exact(version), worker.target, grants);
        if (const auto *failure = std::get_if<prep::Unavailable>(&result))
        {
            Assert::Fail(std::wstring(failure->reason.begin(), failure->reason.end()).c_str());
        }

        const auto &action = std::get<prep::Action>(result);
        Assert::IsTrue(prep::prepare(action, worker.target, grants) == prep::Outcome::Installed);
        Assert::IsTrue(dh::observe_custom_requirement(worker.target, tool).version == version);
    }
};
