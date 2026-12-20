#include "darkhephy/application/secret_access.hpp"
#include "darkhephy/unreal/unreal_package.hpp"
#include "darkhephy/unreal/unreal_ugs.hpp"
#include "workflow_runtime.hpp"
#include <darkhephy/platform_contracts/effects.hpp>
#include <fstream>

namespace dh::production
{
void record_perforce_publication(const Providers &providers, const ArchiveBinding &effect,
                                 const artifacts::ZipExport &archive,
                                 const artifacts::ArchiveVersion &version, const fs::path &output,
                                 const application::RunReports &reports)
{
    const auto receipt =
        providers.publish_ugs_archive(effect.destination, archive, version, output, stop_if_cancelled);
    const auto pending = output / "receipt.pending";
    std::ofstream stream(pending, std::ios::binary);
    stream.exceptions(std::ios::badbit | std::ios::failbit);
    stream << receipt;
    stream.close();
    fs::rename(pending, output / artifacts::receipt_filename);
    reports.path({application::RunPathKind::PublicationReceipt, output / artifacts::receipt_filename});
}

std::optional<std::string> public_environment(std::string_view name);

application::Outcome run_ugs_application(const WorkflowOptions &o, const ResolvedPlan &plan)
{
    if (o.managed_setup_only || provisioning::has_machine_install_authority() || o.out.empty())
    {
        throw std::invalid_argument(
            "Run the independent UGS workflow from a standard worker with --engine and fresh external --out");
    }

    const auto engine = require_engine_root(o);
    const auto output = fs::weakly_canonical(fs::absolute(o.out));
    if (artifacts::contains_physical_path(fs::canonical(engine), output) || fs::exists(output))
    {
        throw std::invalid_argument(
            "UGS application output must be fresh and outside the Perforce source root");
    }

    const auto steps = plan.steps();
    if (steps.size() == 2)
    {
        o.providers.validate_ugs_archive(steps.back().archive_publish->destination, output);
    }

    require_machine_recovery_clear();
    fs::create_directories(output.parent_path());
    if (!fs::create_directory(output))
    {
        throw std::runtime_error("UGS application run output is already in use");
    }

    platform::watch_cancellation();
    const UnrealProcessContext process{{}, platform::cancellation_requested};
    const auto resume_receipt = public_environment(ugs_resume_receipt);
    const auto resume_pin = public_environment(ugs_resume_sha256);
    if (resume_receipt.has_value() != resume_pin.has_value())
    {
        throw std::invalid_argument("Set both the UGS resume receipt and its independent SHA-256 pin");
    }

    const auto channel = *steps.front().ugs_update;
    const auto step_output = output / (step_directory_prefix + std::to_string(1));
    const auto [archive, version] =
        resume_receipt ? unreal_detail::resume_ugs_application(engine, channel, step_output,
                                                               from_utf8(*resume_receipt), *resume_pin,
                                                               stop_if_cancelled, o.providers.ugs_application)
                       : unreal_detail::build_ugs_application(engine, channel, step_output, process,
                                                              stop_if_cancelled, o.providers.ugs_application);
    o.report.path({application::RunPathKind::UgsArchive, archive.path, Operation::UgsUpdate});
    if (steps.size() == 2)
    {
        record_perforce_publication(o.providers, *steps.back().archive_publish, archive, version,
                                    output / (step_directory_prefix + std::to_string(2)), o.report);
    }

    return application::Outcome::Complete;
}
} // namespace dh::production
