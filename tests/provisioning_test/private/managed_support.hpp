#pragma once
#include <test_support/result_test/assertions.hpp>

#include "worker_support.hpp"

namespace tests
{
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
            recipe,
            prep::MachineInstallRecipe{managed_scope,
                                       version,
                                       {file, dh::testing::expect_value(dh::artifacts::measure(file)).sha256},
                                       {"--managed-fixture", dh::path_utf8(destination), std::move(mode),
                                        "spaces \"quote\" & %literal% \\"}});
        policy.grants.emplace(recipe, managed_scope);
        auto preview = prep::preview_machine_install(managed_scope.component,
                                                     env::VersionConstraint::exact(version), policy);
        Assert::IsTrue(std::holds_alternative<prep::MachineInstallAction>(preview));
        action = std::get<prep::MachineInstallAction>(std::move(preview));
    }

    env::Inspection probe() const
    {
        return env::inspect(action.required, dh::testing::expect_value(
                                                 dh::observe_custom_installation(destination, sdk.kind)));
    }

    prep::MachineInstallResult execute(const prep::Cancellation &stop = {}) const
    {
        // Exercise the production approval, process and verification code with the standard test worker's
        // token.
        return prep::detail::execute_machine_install(
            action, [&](auto) { return dh::Result<env::Inspection>::success(probe()); },
            [&] {
                auto verified = prep::detail::verify_machine_install_inputs(
                    action, [&] { return dh::Result<prep::MachineInstallPolicy>::success(policy); }, stop);
                if (const auto *error = verified.error_if())
                {
                    return prep::MachineInstallResult{error->code == dh::ErrorCode::Cancelled
                                                          ? prep::MachineInstallOutcome::Cancelled
                                                          : prep::MachineInstallOutcome::Failed,
                                                      {},
                                                      error->message};
                }

                auto launched = prep::detail::run_machine_installer(action.install, destination, stop);
                if (const auto *error = launched.error_if())
                {
                    return prep::MachineInstallResult{error->code == dh::ErrorCode::Cancelled
                                                          ? prep::MachineInstallOutcome::Cancelled
                                                          : prep::MachineInstallOutcome::Failed,
                                                      {},
                                                      error->message};
                }

                return std::move(*launched.value_if());
            },
            stop);
    }
};

} // namespace tests
