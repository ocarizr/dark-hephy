#pragma once

#include <application/publication_policy.hpp>
#include <provisioning/preparation.hpp>

namespace dh::production
{
inline constexpr auto source_setup_directory = "source-setup";
inline constexpr auto environment_report_filename = "environment.json";

struct EnvironmentRunReport
{
    std::vector<provisioning::PreparationRecord> preparation;
    EnvironmentInspection verification;
};

Result<provisioning::Grants> read_preparation_grants(
    const std::function<std::optional<HostProfile>()> &read_profile);
void prepare_workflow_dependencies(std::span<const provisioning::Action>, const OperatorProfile &,
                                   EnvironmentRunReport &);
void write_environment_report(const std::filesystem::path &, const EnvironmentPlan &,
                              const EnvironmentRunReport &, std::string_view failure = {});
void activate_environment(const EnvironmentPlan &, const EnvironmentInspection &, platform::ProcessContext &,
                          bool checkout_pending = false);
} // namespace dh::production
