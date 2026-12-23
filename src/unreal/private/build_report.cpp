#include "build_evidence.hpp"
#include <fstream>
#include <result/throwing_boundary.hpp>
#include <stdexcept>

namespace dh::unreal_detail
{
namespace
{
std::string_view outcome_name(BuildOutcome outcome)
{
    switch (outcome)
    {
    case BuildOutcome::Succeeded:
        return "succeeded";
    case BuildOutcome::Failed:
        return "failed";
    case BuildOutcome::Cancelled:
        return "cancelled";
    case BuildOutcome::Error:
        return "error";
    case BuildOutcome::EvidenceUnavailable:
        return "evidence_unavailable";
    }

    throw std::logic_error("Unknown Unreal build outcome");
}

} // namespace

void write_build_report(const fs::path &output, const UnrealTools &tools, const fs::path &project,
                        const ResolvedBuild &build, const BuildReport &report)
{
    using artifacts::json_string;
    std::ofstream stream(output / build_report_filename, std::ios::binary);
    stream.exceptions(std::ios::badbit | std::ios::failbit);
    const auto &spec = build.specification;
    stream << "{\"project\":" << json_string(utf8(project))
           << ",\"engine_root\":" << json_string(utf8(tools.root))
           << ",\"role\":" << json_string(dh::legacy::value_or_throw(build::role_name(spec.role)))
           << ",\"configuration\":"
           << json_string(dh::legacy::value_or_throw(build::configuration_name(spec.configuration)))
           << ",\"platform\":"
           << json_string(dh::legacy::value_or_throw(build::platform_name(spec.platform)));
    write_git_workspace(stream, tools.git_workspace);
    auto identity = dh::legacy::value_or_throw(build.identity(unreal_provider));
    if (report.evidence)
    {
        identity.target = report.evidence->target;
    }

    stream << ",\"identity\":" << artifacts::identity_json(identity);
    if (report.evidence || build.target)
    {
        stream << ",\"target\":" << json_string(report.evidence ? report.evidence->target : *build.target);
    }

    stream << ",\"command\":[" << json_string(utf8(tools.dotnet));
    for (const auto &argument : report.arguments)
    {
        stream << ',' << json_string(argument);
    }

    stream << "],\"outcome\":" << json_string(outcome_name(report.outcome));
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
        const auto &evidence = *report.evidence;
        stream << ",\"manifest\":" << json_string(build_manifest_filename)
               << ",\"receipt\":" << json_string(receipt_snapshot_filename)
               << ",\"source_receipt\":" << json_string(utf8(evidence.receipt));
        if (!evidence.engine_launch.empty())
        {
            stream << ",\"engine_launch\":" << json_string(utf8(evidence.engine_launch));
        }

        stream << ",\"binaries\":[";
        std::string_view separator;
        for (const auto &binary : evidence.binaries)
        {
            stream << separator << "{\"path\":" << json_string(utf8(binary.path))
                   << ",\"size\":" << binary.size << '}';
            separator = ",";
        }

        stream << ']';
    }

    stream << "}\n";
    stream.close();
}
} // namespace dh::unreal_detail
