#include "production/workflow_runtime.hpp"
#include <platform_contracts/effects.hpp>
#include <unreal/package_evidence.hpp>

namespace dh::production
{
Result<std::optional<ugs::ResumeReceipt>> read_ugs_resume_receipt()
{
    auto receipt = public_environment("DARKHEPHY_UGS_RESUME_RECEIPT");
    if (auto *error = receipt.error_if())
    {
        return Result<std::optional<ugs::ResumeReceipt>>::failure(std::move(*error));
    }

    auto pin = public_environment("DARKHEPHY_UGS_RESUME_SHA256");
    if (auto *error = pin.error_if())
    {
        return Result<std::optional<ugs::ResumeReceipt>>::failure(std::move(*error));
    }

    return ugs::select_resume_receipt(std::move(*receipt.value_if()), std::move(*pin.value_if()));
}

Result<void> record_perforce_publication(const Providers &providers, const ArchiveBinding &effect,
                                         const artifacts::ZipExport &archive,
                                         const artifacts::ArchiveVersion &version, const fs::path &output,
                                         const application::RunReports &reports)
{
    auto receipt = ugs::publish_archive(effect.destination, archive, version, output, check_stop,
                                        providers.publish_ugs_archive);
    if (auto *error = receipt.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return reports.path({application::RunPathKind::PublicationReceipt, *receipt.value_if()});
}

namespace
{
Result<void> validate_ugs_worker(const WorkflowOptions &o)
{
    constexpr auto required =
        "Run the independent UGS workflow from a standard worker with --engine and fresh external --out";
    if (o.managed_setup_only)
    {
        return Result<void>::failure({ErrorCode::InvalidInput, required});
    }

    auto authority = provisioning::has_machine_install_authority();
    if (auto *error = authority.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*authority.value_if() || o.out.empty())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, required});
    }

    return Result<void>::success();
}

Result<fs::path> ugs_output(const WorkflowOptions &o, const fs::path &engine)
{
    auto absolute = resolve_workflow_path(o.out, fs::absolute, "absolute");
    if (auto *error = absolute.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto output = resolve_workflow_path(*absolute.value_if(), fs::weakly_canonical, "weakly_canonical");
    if (auto *error = output.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto root = resolve_workflow_path(engine, fs::canonical, "canonical");
    if (auto *error = root.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto inside = artifacts::contains_physical_path(*root.value_if(), *output.value_if());
    if (auto *error = inside.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    constexpr auto fresh = "UGS application output must be fresh and outside the Perforce source root";
    if (*inside.value_if())
    {
        return Result<fs::path>::failure({ErrorCode::InvalidInput, fresh});
    }

    auto exists = filesystem_test(*output.value_if(), fs::exists);
    if (auto *error = exists.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    if (*exists.value_if())
    {
        return Result<fs::path>::failure({ErrorCode::InvalidInput, fresh});
    }

    return output;
}

Result<void> prepare_ugs_output(const WorkflowOptions &o, const ResolvedPlan &plan, const fs::path &output)
{
    const auto &steps = plan.steps();
    if (steps.size() == 2)
    {
        auto authorized = o.providers.validate_ugs_archive(steps.back().archive_publish->destination, output);
        if (auto *error = authorized.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto clear = require_machine_recovery_clear(o);
    if (auto *error = clear.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::error_code status;
    fs::create_directories(output.parent_path(), status);
    if (status)
    {
        return Result<void>::failure(filesystem_failure("create_directories", output.parent_path(), status));
    }

    if (!fs::create_directory(output, status))
    {
        if (status)
        {
            return Result<void>::failure(filesystem_failure("create_directory", output, status));
        }

        return Result<void>::failure(
            {ErrorCode::InvalidState, "UGS application run output is already in use"});
    }

    return platform::watch_cancellation();
}

Result<ugs::Archive> ugs_application_archive(const WorkflowOptions &o, const fs::path &engine,
                                             artifacts::UgsChannel channel, const fs::path &step_output)
{
    auto selected = read_ugs_resume_receipt();
    if (auto *error = selected.error_if())
    {
        return Result<ugs::Archive>::failure(std::move(*error));
    }

    if (const auto &resume = *selected.value_if())
    {
        auto path = resume->path();
        if (auto *error = path.error_if())
        {
            return Result<ugs::Archive>::failure(std::move(*error));
        }

        return ugs::resume_application(engine, channel, step_output, *path.value_if(), resume->pin,
                                       check_stop, o.providers.ugs_application);
    }

    return ugs::build_application(engine, channel, step_output, check_stop, o.providers.ugs_application);
}
} // namespace

Result<application::Outcome> run_ugs_application(const WorkflowOptions &o, const ResolvedPlan &plan)
{
    auto worker = validate_ugs_worker(o);
    if (auto *error = worker.error_if())
    {
        return Result<application::Outcome>::failure(std::move(*error));
    }

    auto root = require_engine_root(o);
    if (auto *error = root.error_if())
    {
        return Result<application::Outcome>::failure(std::move(*error));
    }

    auto selected = ugs_output(o, *root.value_if());
    if (auto *error = selected.error_if())
    {
        return Result<application::Outcome>::failure(std::move(*error));
    }

    const auto &output = *selected.value_if();
    auto prepared = prepare_ugs_output(o, plan, output);
    if (auto *error = prepared.error_if())
    {
        return Result<application::Outcome>::failure(std::move(*error));
    }

    const auto &steps = plan.steps();
    const auto channel = *steps.front().ugs_update;
    const auto step_output = output / (step_directory_prefix + std::to_string(1));
    auto packed = ugs_application_archive(o, *root.value_if(), channel, step_output);
    if (auto *error = packed.error_if())
    {
        return Result<application::Outcome>::failure(std::move(*error));
    }

    const auto &[archive, version] = *packed.value_if();
    auto reported = o.report.path({application::RunPathKind::UgsArchive, archive.path, Operation::UgsUpdate});
    if (auto *error = reported.error_if())
    {
        return Result<application::Outcome>::failure(std::move(*error));
    }

    if (steps.size() == 2)
    {
        auto published =
            record_perforce_publication(o.providers, *steps.back().archive_publish, archive, version,
                                        output / (step_directory_prefix + std::to_string(2)), o.report);
        if (auto *error = published.error_if())
        {
            return Result<application::Outcome>::failure(std::move(*error));
        }
    }

    return Result<application::Outcome>::success(application::Outcome::Complete);
}
} // namespace dh::production
