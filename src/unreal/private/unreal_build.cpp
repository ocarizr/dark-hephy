#include "unreal_build_evidence.hpp"
#include <stdexcept>

namespace dh::unreal_detail
{
engine::CompletedOperation compile(const UnrealTools &tools, const engine::BoundOperation &step,
                                   HostTarget host, const fs::path &project, const fs::path &output,
                                   const UnrealProcessContext &process)
{
    if (!step.build || (step.operation == Operation::Build && !step.build->target))
    {
        throw std::logic_error("Compilation requires a resolved Unreal build target");
    }

    if (!fs::create_directory(output))
    {
        throw std::runtime_error("Build evidence directory already exists: " + utf8(output));
    }

    const auto &build = *step.build;
    const auto source = fs::absolute(project).lexically_normal().make_preferred();
    const auto manifest = output / build_manifest_filename;
    BuildReport report{build_arguments(tools, build, host, source, manifest)};
    const auto cancelled = [&] { return process.cancelled && process.cancelled(); };
    try
    {
        report.exit_code = launch(tools.dotnet, report.arguments, process);
        if (cancelled())
        {
            throw std::runtime_error("Run cancelled");
        }
    }
    catch (const std::exception &error)
    {
        report.outcome = cancelled() ? BuildOutcome::Cancelled : BuildOutcome::Error;
        report.error = error.what();
        write_build_report(output, tools, source, build, report);
        throw;
    }

    if (*report.exit_code == 0)
    {
        try
        {
            report.evidence = collect_build_evidence(manifest, build, host, source, tools.root);
            report.outcome = BuildOutcome::Succeeded;
        }
        catch (const std::runtime_error &error)
        {
            report.outcome = BuildOutcome::EvidenceUnavailable;
            report.error = error.what();
        }
    }
    else
    {
        report.outcome = BuildOutcome::Failed;
    }

    write_build_report(output, tools, source, build, report);

    engine::CompletedOperation completed{*report.exit_code, {}, report.error};
    if (report.evidence)
    {
        completed.product = engine::BuildEvidence{output / receipt_snapshot_filename};
    }

    return completed;
}
} // namespace dh::unreal_detail
