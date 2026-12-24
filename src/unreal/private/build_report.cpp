#include "build_evidence.hpp"
#include <platform_contracts/paths.hpp>
#include <sstream>

namespace dh::unreal_detail
{
namespace
{
Result<std::string_view> outcome_name(BuildOutcome outcome)
{
    switch (outcome)
    {
    case BuildOutcome::Succeeded:
        return Result<std::string_view>::success("succeeded");
    case BuildOutcome::Failed:
        return Result<std::string_view>::success("failed");
    case BuildOutcome::Cancelled:
        return Result<std::string_view>::success("cancelled");
    case BuildOutcome::Error:
        return Result<std::string_view>::success("error");
    case BuildOutcome::EvidenceUnavailable:
        return Result<std::string_view>::success("evidence_unavailable");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidState, "Unknown Unreal build outcome"});
}

Result<void> write_report_identity(std::ostream &stream, const UnrealTools &tools, const fs::path &project,
                                   const ResolvedBuild &build, const BuildReport &report)
{
    using artifacts::json_string;
    const auto &spec = build.specification;
    auto project_text = platform::path_to_utf8(project);
    auto engine_text = platform::path_to_utf8(tools.root);
    for (auto *path : {&project_text, &engine_text})
    {
        if (auto *error = path->error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto role = build::role_name(spec.role);
    auto configuration = build::configuration_name(spec.configuration);
    auto platform_name = build::platform_name(spec.platform);
    for (auto *name : {&role, &configuration, &platform_name})
    {
        if (auto *error = name->error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    auto identity = build.identity(unreal_provider);
    if (auto *error = identity.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (report.evidence)
    {
        identity.value_if()->target = report.evidence->target;
    }

    auto identity_json = artifacts::identity_json(*identity.value_if());
    if (auto *error = identity_json.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    stream << "{\"project\":" << json_string(*project_text.value_if())
           << ",\"engine_root\":" << json_string(*engine_text.value_if())
           << ",\"role\":" << json_string(*role.value_if())
           << ",\"configuration\":" << json_string(*configuration.value_if())
           << ",\"platform\":" << json_string(*platform_name.value_if());
    auto workspace = write_git_workspace(stream, tools.git_workspace);
    if (!workspace)
    {
        return workspace;
    }

    stream << ",\"identity\":" << *identity_json.value_if();
    if (identity.value_if()->target)
    {
        stream << ",\"target\":" << json_string(*identity.value_if()->target);
    }

    return Result<void>::success();
}

Result<void> write_report_evidence(std::ostream &stream, const BuildEvidence &evidence)
{
    using artifacts::json_string;
    auto source = platform::path_to_utf8(evidence.receipt);
    if (auto *error = source.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    stream << ",\"manifest\":" << json_string(build_manifest_filename)
           << ",\"receipt\":" << json_string(receipt_snapshot_filename)
           << ",\"source_receipt\":" << json_string(*source.value_if());
    if (!evidence.engine_launch.empty())
    {
        auto launch = platform::path_to_utf8(evidence.engine_launch);
        if (auto *error = launch.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        stream << ",\"engine_launch\":" << json_string(*launch.value_if());
    }

    stream << ",\"binaries\":[";
    std::string_view separator;
    for (const auto &binary : evidence.binaries)
    {
        auto path = platform::path_to_utf8(binary.path);
        if (auto *error = path.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        stream << separator << "{\"path\":" << json_string(*path.value_if()) << ",\"size\":" << binary.size
               << '}';
        separator = ",";
    }

    stream << ']';
    return Result<void>::success();
}
} // namespace

Result<void> write_build_report(const fs::path &output, const UnrealTools &tools, const fs::path &project,
                                const ResolvedBuild &build, const BuildReport &report)
{
    using artifacts::json_string;
    std::ostringstream stream;
    auto header = write_report_identity(stream, tools, project, build, report);
    if (!header)
    {
        return header;
    }

    auto executable = platform::path_to_utf8(tools.dotnet);
    if (auto *error = executable.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto outcome = outcome_name(report.outcome);
    if (auto *error = outcome.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    stream << ",\"command\":[" << json_string(*executable.value_if());
    for (const auto &argument : report.arguments)
    {
        stream << ',' << json_string(argument);
    }

    stream << "],\"outcome\":" << json_string(*outcome.value_if());
    if (report.exit_code)
    {
        stream << ",\"exit_code\":" << *report.exit_code;
    }

    if (!report.error.empty())
    {
        stream << ",\"reason\":" << json_string(report.error);
    }

    if (report.evidence)
    {
        auto written = write_report_evidence(stream, *report.evidence);
        if (!written)
        {
            return written;
        }
    }

    stream << "}\n";
    return write_evidence(output / build_report_filename, stream.str());
}
} // namespace dh::unreal_detail
