#include "build_evidence.hpp"
#include <platform_contracts/paths.hpp>

namespace dh::unreal_detail
{
namespace
{
Result<void> create_build_output(const fs::path &output)
{
    std::error_code status;
    if (fs::create_directory(output, status))
    {
        return Result<void>::success();
    }

    if (status)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot create build evidence directory: " + status.message()});
    }

    auto path = platform::path_to_utf8(output);
    return Result<void>::failure(
        {ErrorCode::IoFailure, path ? "Build evidence directory already exists: " + *path.value_if()
                                    : "Build evidence directory already exists"});
}

void observe_evidence(BuildReport &report, const fs::path &manifest, const ResolvedBuild &build,
                      HostTarget host, const fs::path &source, const fs::path &engine)
{
    auto evidence = collect_build_evidence(manifest, build, host, source, engine);
    if (auto *error = evidence.error_if())
    {
        report.outcome = BuildOutcome::EvidenceUnavailable;
        report.error = std::move(error->message);
        return;
    }

    report.evidence.emplace(std::move(*evidence.value_if()));
    report.outcome = BuildOutcome::Succeeded;
}

Result<engine::CompletedOperation> finish_build(const fs::path &output, const UnrealTools &tools,
                                                const fs::path &source, const ResolvedBuild &build,
                                                const BuildReport &report, std::optional<Error> error)
{
    auto written = write_build_report(output, tools, source, build, report);
    if (auto *failure = written.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*failure));
    }

    if (error)
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    engine::CompletedOperation completed{report.exit_code.value_or(1), {}, report.error};
    if (report.evidence)
    {
        completed.product = engine::BuildEvidence{output / receipt_snapshot_filename};
    }

    return Result<engine::CompletedOperation>::success(std::move(completed));
}
} // namespace

Result<engine::CompletedOperation> compile(const UnrealTools &tools, const engine::BoundOperation &step,
                                           HostTarget host, const fs::path &project, const fs::path &output,
                                           const UnrealProcessContext &process)
{
    if (!step.build || (step.operation == Operation::Build && !step.build->target))
    {
        return Result<engine::CompletedOperation>::failure(
            {ErrorCode::InvalidState, "Compilation requires a resolved Unreal build target"});
    }

    auto prepared = create_build_output(output);
    if (auto *error = prepared.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    const auto &build = *step.build;
    std::error_code status;
    const auto source = fs::absolute(project, status).lexically_normal().make_preferred();
    if (status)
    {
        return Result<engine::CompletedOperation>::failure(
            {ErrorCode::IoFailure, "Cannot resolve Unreal build project: " + status.message()});
    }

    const auto manifest = output / build_manifest_filename;
    auto arguments = build_arguments(tools, build, host, source, manifest);
    if (auto *error = arguments.error_if())
    {
        return Result<engine::CompletedOperation>::failure(std::move(*error));
    }

    BuildReport report{std::move(*arguments.value_if())};
    auto launched = launch(tools.dotnet, report.arguments, process);
    std::optional<Error> failure;
    if (auto *error = launched.error_if())
    {
        failure.emplace(std::move(*error));
    }
    else
    {
        report.exit_code = *launched.value_if();
    }

    if (process.cancelled && process.cancelled())
    {
        if (!failure)
        {
            failure.emplace(ErrorCode::Cancelled, "Run cancelled");
        }

        report.outcome = BuildOutcome::Cancelled;
    }

    if (failure)
    {
        report.error = failure->message;
    }
    else if (report.exit_code == 0)
    {
        observe_evidence(report, manifest, build, host, source, tools.root);
    }
    else
    {
        report.outcome = BuildOutcome::Failed;
    }

    return finish_build(output, tools, source, build, report, std::move(failure));
}
} // namespace dh::unreal_detail
