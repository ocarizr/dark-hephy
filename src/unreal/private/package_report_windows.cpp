#include "selected_package.hpp"
#include <iostream>
#include <platform_contracts/legacy/paths.hpp>
#include <ranges>
#include <result/throwing_boundary.hpp>
#include <sstream>

namespace dh::unreal_detail
{
using artifacts::json_string;

void write_observed_evidence(std::ostream &report, const ObservedPackage &evidence)
{
    report << "{\"archive\":" << json_string(evidence.archive)
           << ",\"entry\":" << json_string(evidence.package.entry)
           << ",\"listing\":" << json_string(evidence.listing) << '}';
}

void write_sequence(std::ostream &report, std::string_view field, auto &&values)
{
    report << ",\n" << json_string(field) << ":[";
    std::string_view comma;
    for (const auto &value : values)
    {
        report << comma << json_string(value);
        comma = ",";
    }

    report << ']';
}

ContentReport write_content_report(const fs::path &output, const dh::ResolvedContentPolicy &selection,
                                   const dh::build::Identity &identity, const dh::ExpectedPackages &expected,
                                   const StageInventory &inventory, const dh::PackageReasons &selected,
                                   const dh::PackageComparison &comparison, bool complete)
{
    namespace content = dh::content;
    const auto status = complete ? "complete" : "incomplete";
    const auto &policy = selection.policy;
    const bool map_check = policy.unlisted_maps != content::Severity::Ignore;
    std::ostringstream report;
    report << "{\n\"schema\":1,\n\"mode\":\"enforcement\",\n\"status\":" << json_string(status)
           << ",\n\"identity\":" << dh::artifacts::identity_json(identity)
           << ",\n\"inventory\":\"inventory.json\",\n\"container\":"
           << (inventory.mode ? json_string(dh::unreal_detail::package_container_name(*inventory.mode))
                              : "null")
           << ",\n\"policy\":{\"name\":" << json_string(selection.name) << ','
           << json_string(content::editor_content_field) << ':'
           << json_string(dh::legacy::value_or_throw(content::severity_name(policy.editor_content))) << ','
           << json_string(content::restricted_content_field) << ':'
           << json_string(dh::legacy::value_or_throw(content::severity_name(policy.restricted_content)));
    if (map_check)
    {
        report << ',' << json_string(content::unlisted_maps_field) << ':'
               << json_string(dh::legacy::value_or_throw(content::severity_name(policy.unlisted_maps)));
    }

    write_sequence(report, content::restricted_paths_field, policy.restricted_paths);
    write_sequence(report, content::allowed_paths_field, policy.allowed_paths);
    report << '}';
    write_sequence(report, "selected_scenes", std::views::keys(selected));

    report << ",\n\"findings\":[";

    size_t count = 0;
    size_t editor = 0;
    size_t unlisted = 0;
    ContentReport result{};
    for (const auto &[id, evidence] : inventory.packages)
    {
        const auto findings = dh::unreal_content_findings(
            policy, id, map_check && dh::is_unlisted_map(id, evidence.package, selected));
        if (complete && comparison.unexpected.contains(id) &&
            content::decision(findings) == content::Severity::Report)
        {
            result.explained.insert(id);
        }

        for (const auto &finding : findings)
        {
            report << (count == 0 ? "" : ",") << "\n{\"package_id\":" << json_string(id) << ",\"kind\":"
                   << json_string(dh::legacy::value_or_throw(content::finding_kind_name(finding.kind)))
                   << ",\"matched_path\":" << json_string(finding.path)
                   << ",\"reason\":" << json_string(finding.reason) << ",\"severity\":"
                   << json_string(dh::legacy::value_or_throw(content::severity_name(finding.severity)))
                   << ",\"expected\":" << (expected.contains(id) ? "true" : "false") << ",\"evidence\":";
            write_observed_evidence(report, evidence);
            report << '}';
            ++count;
            editor += finding.kind == content::FindingKind::EditorContent;
            unlisted += finding.kind == content::FindingKind::UnlistedMaps;
            result.blocked += finding.severity == content::Severity::Block;
            result.qualification.warnings += finding.severity == content::Severity::Report;
        }
    }

    report << "],\n\"counts\":{\"packages_scanned\":" << inventory.packages.size()
           << ",\"editor_content\":" << editor << ",\"restricted_content\":" << count - editor - unlisted;
    if (map_check)
    {
        report << ',' << json_string(content::unlisted_maps_field) << ':' << unlisted;
    }

    report << ",\"findings\":" << count << ",\"warnings\":" << result.qualification.warnings
           << ",\"blocking\":" << result.blocked << '}';
    const auto decision = result.blocked ? "blocked"
                          : !complete    ? "undetermined"
                          : count        ? "warnings"
                                         : "clean";
    report << ",\n\"decision\":" << json_string(decision);
    write_sequence(report, "explained_unexpected", result.explained);
    report << "\n}\n";
    const auto document = report.str();
    write_evidence(output / content_report_filename, document);
    result.qualification.report_sha256 = dh::artifacts::sha256(document);
    result.qualification.explained_unexpected = result.explained.size();
    std::cout << "Content policy @" << selection.name << " (" << status << ", " << decision << "): " << count
              << " finding(s) across " << inventory.packages.size() << " observed package(s). See "
              << content_report_filename << ".\n";
    return result;
}

void write_inventory(const fs::path &output, const SelectedPackageBuild &build,
                     const dh::build::Identity &identity, const fs::path &boot_executable,
                     const dh::ExpectedPackages &expected, const StageInventory &inventory,
                     const dh::PackageComparison &comparison, std::string_view status,
                     std::optional<bool> booted, const std::vector<std::string> &errors,
                     const std::optional<std::string> &name, dh::PackageContainer requested,
                     const std::optional<ContentReport> &policy,
                     const std::optional<dh::source_control::GitWorkspace> &workspace)
{
    using dh::PackageContainer;
    const auto format = inventory.mode.value_or(requested);
    const auto config = dh::legacy::value_or_throw(dh::build::configuration_label(identity.configuration));
    std::ostringstream report;
    report << "{\n\"schema\":1,\n\"status\":" << json_string(status)
           << ",\n\"engine\":" << json_string(build.label) << ",\n\"mode\":"
           << json_string("Windows x64 / Win64 " + std::string(config) +
                          (format == PackageContainer::Pak       ? " legacy Pak"
                           : format == PackageContainer::IoStore ? " IoStore"
                                                                 : " project default"))
           << ",\n\"requested_container\":"
           << json_string(dh::unreal_detail::package_container_name(requested)) << ",\n\"container\":"
           << (inventory.mode ? json_string(dh::unreal_detail::package_container_name(*inventory.mode))
                              : "null")
           << ",\n\"role\":" << json_string(dh::legacy::value_or_throw(dh::build::role_name(identity.role)))
           << ",\n\"configuration\":"
           << json_string(dh::legacy::value_or_throw(dh::build::configuration_name(identity.configuration)))
           << ",\n\"platform\":"
           << json_string(dh::legacy::value_or_throw(dh::build::platform_name(identity.platform)))
           << ",\n\"identity\":" << dh::artifacts::identity_json(identity);
    dh::unreal_detail::write_git_workspace(report, workspace);
    if (identity.target)
    {
        report << ",\n\"target\":" << json_string(*identity.target);
    }

    if (name)
    {
        report << ",\n\"name\":" << json_string(*name);
    }

    if (!boot_executable.empty())
    {
        report << ",\n\"boot_executable\":" << json_string(stage_path(boot_executable));
    }

    report << ",\n\"boot_verified\":" << (booted ? (*booted ? "true" : "false") : "null") << ",\n\"files\":{";
    std::string_view separator;
    for (const auto &[path, digest] : inventory.files)
    {
        report << separator << '\n'
               << json_string(utf8(dh::from_utf8(path).make_preferred())) << ':'
               << json_string(digest.sha256);
        separator = ",";
    }

    report << "},\n\"expected\":{";
    separator = "";
    for (const auto &[id, evidence] : expected)
    {
        report << separator << '\n'
               << json_string(id) << ":{\"reason\":" << json_string(evidence.reason) << ",\"evidence\":"
               << json_string(evidence.required ? "project/Saved/Reports/AssetRegistryStatePages"
                                                : "engine-startup.stdout.log")
               << ",\"required\":" << (evidence.required ? "true" : "false") << '}';
        separator = ",";
    }

    report << "},\n\"observed\":{";
    separator = "";
    for (const auto &[id, evidence] : inventory.packages)
    {
        report << separator << '\n' << json_string(id) << ':';
        write_observed_evidence(report, evidence);
        separator = ",";
    }

    report << '}';
    write_sequence(report, "missing", comparison.missing);
    write_sequence(report, "unexpected", comparison.unexpected);
    if (policy)
    {
        write_sequence(report, "explained_unexpected", policy->explained);
        write_sequence(report, "unexplained_unexpected",
                       comparison.unexpected | std::views::filter([&](const auto &id) {
                           return !policy->explained.contains(id);
                       }));
    }

    write_sequence(report, "errors", errors);
    report << "\n}\n";
    write_evidence(output / "inventory.json", report.str());
}
} // namespace dh::unreal_detail
