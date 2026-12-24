#include "setup_internals.hpp"
#include <artifacts/publication_compatibility.hpp>
#include <environment/dependency_inspection.hpp>
#include <fstream>
#include <iostream>
#include <platform_contracts/legacy/paths.hpp>

namespace
{
namespace dhp = dh::provisioning;
namespace fs = std::filesystem;
namespace env = dh::environment;

constexpr env::Version fixture_version{3, 2};
constexpr auto fixture_component = dhp::MachineComponent::WindowsSdk;

dhp::MachineInstallResult launch_fixture(const dhp::MachineInstallAction &action, const fs::path &target,
                                         const fs::path &journal, std::string_view recipe,
                                         const dhp::Cancellation &stop)
{
    auto result = dhp::detail::run_machine_installer(action.install, target, stop, [&] {
        std::ofstream log(journal, std::ios::app);
        if (!(log << recipe << '\n'))
        {
            return dh::Result<void>::failure({dh::ErrorCode::IoFailure, "Cannot record fixture launch"});
        }

        return dh::Result<void>::success();
    });
    if (const auto *error = result.error_if())
    {
        return dhp::MachineInstallResult{error->code == dh::ErrorCode::Cancelled
                                             ? dhp::MachineInstallOutcome::Cancelled
                                             : dhp::MachineInstallOutcome::Failed,
                                         {},
                                         error->message};
    }

    return std::move(*result.value_if());
}

dhp::MachineInstallPolicy fixture_policy(const fs::path &payload, const std::string &digest,
                                         const fs::path &target, const std::string &recipe,
                                         const wchar_t *mode)
{
    const dhp::MachineInstallScope scope{dhp::managed_install_revision, dhp::MachinePlatform::Win64,
                                         fixture_component};
    return dhp::MachineInstallPolicy{{{recipe,
                                       {scope,
                                        fixture_version,
                                        {payload, digest},
                                        {"--managed-fixture", dh::path_utf8(target),
                                         dh::path_utf8(fs::path(mode)), "spaces \"quote\" & %literal% \\"}}}},
                                     {{recipe, scope}}};
}

int managed_worker(const fs::path &root, const fs::path &payload, const wchar_t *worker, const wchar_t *mode)
{
    constexpr int installed = 10;
    constexpr int reused = 11;
    constexpr int cancelled = 12;
    constexpr int failed = 13;
    const std::wstring lock = L"Local\\DarkHephy.Provisioning.Test." + root.filename().wstring();
    const auto waiting = root / (std::wstring(worker) + L"-waiting");
    const auto cancel = root / (std::wstring(worker) + L"-cancel");
    const auto revoke = root / (std::wstring(worker) + L"-revoke");
    const auto target = root / "worker dependencies";
    const auto required = env::VersionConstraint::exact(fixture_version);
    const auto recipe = dh::path_utf8(fs::path(worker));
    const auto measured = dh::artifacts::measure(payload);
    if (const auto *error = measured.error_if())
    {
        std::cerr << error->message << '\n';
        return failed;
    }

    const auto policy = fixture_policy(payload, measured.value_if()->sha256, target, recipe, mode);
    const auto action = std::get<dhp::MachineInstallAction>(
        dhp::preview_machine_install(fixture_component, required, policy));
    int waits = 0;
    const auto stop = [&] {
        if (++waits == 2)
        {
            std::ofstream(waiting) << "waiting\n";
        }

        return fs::exists(cancel);
    };
    int status = failed;
    auto locked =
        dhp::detail::with_machine_install_lock(lock.c_str(), false, stop, [&]() -> dh::Result<void> {
            auto approved = dhp::detail::verify_machine_install_inputs(
                action,
                [&] {
                    auto current = policy;
                    if (fs::exists(revoke))
                    {
                        current.grants.clear();
                    }

                    return dh::Result<dhp::MachineInstallPolicy>::success(std::move(current));
                },
                stop);
            if (!approved)
            {
                return approved;
            }

            const auto result = dhp::detail::execute_machine_install(
                action,
                [&](auto) {
                    auto observed = dh::observe_custom_installation(target, env::RequirementKind::sdk);
                    if (auto *error = observed.error_if())
                    {
                        return dh::Result<env::Inspection>::failure(std::move(*error));
                    }

                    return dh::Result<env::Inspection>::success(env::inspect(required, *observed.value_if()));
                },
                [&] { return launch_fixture(action, target, root / "launches", recipe, stop); }, stop);
            using enum dhp::MachineInstallOutcome;
            if (result.outcome == Installed)
            {
                status = installed;
            }
            else if (result.outcome == Reused)
            {
                status = reused;
            }
            else if (result.outcome == Cancelled)
            {
                status = cancelled;
            }

            return dh::Result<void>::success();
        });
    if (auto *error = locked.error_if())
    {
        if (error->code == dh::ErrorCode::Cancelled)
        {
            return cancelled;
        }

        if (error->code != dh::ErrorCode::InvalidInput)
        {
            std::cerr << error->message << '\n';
        }
    }

    return status;
}
} // namespace

int wmain(int argc, wchar_t **argv)
{
    if (argc == 6 && std::wstring_view(argv[1]) == L"--managed-worker")
    {
        return managed_worker(argv[2], argv[3], argv[4], argv[5]);
    }

    namespace dhp = dh::provisioning;
    namespace fs = std::filesystem;
    if (argc != 4 || std::wstring_view(argv[1]) != L"--prepare-worker")
    {
        return 1;
    }

    const dh::environment::RequirementId sdk{dh::environment::RequirementKind::sdk, "fixture"};
    constexpr dh::environment::Version version{3, 2};
    const fs::path root(argv[2]);
    const fs::path payload(argv[3]);
    const auto measured = dh::artifacts::measure(payload);
    if (const auto *error = measured.error_if())
    {
        std::cerr << error->message << '\n';
        return 3;
    }

    const dhp::Grants grants{
        {sdk, {version, dhp::UnattendedInstaller{payload, measured.value_if()->sha256}}}};
    const auto action = dhp::preview(sdk, dh::environment::VersionConstraint::exact(version), root, grants);
    if (const auto *prepared = std::get_if<dhp::Action>(&action))
    {
        const auto result = dhp::prepare(*prepared, root, grants);
        if (const auto *error = result.error_if())
        {
            std::cerr << error->message << '\n';
            return 3;
        }

        return 0;
    }

    return 2;
}
