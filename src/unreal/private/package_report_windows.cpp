#include "selected_package.hpp"
#include <iostream>
#include <platform_contracts/paths.hpp>
#include <ranges>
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

namespace
{
Result<std::string> container_json(std::optional<PackageContainer> mode)
{
    if (!mode)
    {
        return Result<std::string>::success("null");
    }

    auto name = package_container_name(*mode);
    if (auto *error = name.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return Result<std::string>::success(json_string(*name.value_if()));
}

Result<void> write_finding(std::ostream &report, const content::Finding &finding, std::string_view id,
                           const ObservedPackage &evidence, bool expected, bool first)
{
    auto kind = content::finding_kind_name(finding.kind);
    if (auto *error = kind.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto severity = content::severity_name(finding.severity);
    if (auto *error = severity.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    report << (first ? "" : ",") << "\n{\"package_id\":" << json_string(id)
           << ",\"kind\":" << json_string(*kind.value_if())
           << ",\"matched_path\":" << json_string(finding.path)
           << ",\"reason\":" << json_string(finding.reason)
           << ",\"severity\":" << json_string(*severity.value_if())
           << ",\"expected\":" << (expected ? "true" : "false") << ",\"evidence\":";
    write_observed_evidence(report, evidence);
    report << '}';
    return Result<void>::success();
}

Result<void> write_content_header(std::ostream &report, const ResolvedContentPolicy &selection,
                                  const dh::build::Identity &identity, const StageInventory &inventory,
                                  std::string_view status)
{
    const auto &policy = selection.policy;
    const bool map_check = policy.unlisted_maps != content::Severity::Ignore;
    auto identity_text = artifacts::identity_json(identity);
    if (auto *error = identity_text.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto container = container_json(inventory.mode);
    if (auto *error = container.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto editor_severity = content::severity_name(policy.editor_content);
    if (auto *error = editor_severity.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto restricted_severity = content::severity_name(policy.restricted_content);
    if (auto *error = restricted_severity.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    report << "{\n\"schema\":1,\n\"mode\":\"enforcement\",\n\"status\":" << json_string(status)
           << ",\n\"identity\":" << *identity_text.value_if()
           << ",\n\"inventory\":\"inventory.json\",\n\"container\":" << *container.value_if()
           << ",\n\"policy\":{\"name\":" << json_string(selection.name) << ','
           << json_string(content::editor_content_field) << ':' << json_string(*editor_severity.value_if())
           << ',' << json_string(content::restricted_content_field) << ':'
           << json_string(*restricted_severity.value_if());
    if (map_check)
    {
        auto severity = content::severity_name(policy.unlisted_maps);
        if (auto *error = severity.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        report << ',' << json_string(content::unlisted_maps_field) << ':'
               << json_string(*severity.value_if());
    }

    write_sequence(report, content::restricted_paths_field, policy.restricted_paths);
    write_sequence(report, content::allowed_paths_field, policy.allowed_paths);
    report << '}';
    return Result<void>::success();
}

Result<void> write_inventory_header(std::ostream &report, const SelectedPackageBuild &build,
                                    const dh::build::Identity &identity, const StageInventory &inventory,
                                    std::string_view status, PackageContainer requested,
                                    const std::optional<source_control::GitWorkspace> &workspace)
{
    using dh::PackageContainer;
    const auto format = inventory.mode.value_or(requested);
    auto config = dh::build::configuration_label(identity.configuration);
    if (auto *error = config.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto requested_name = package_container_name(requested);
    if (auto *error = requested_name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto container = container_json(inventory.mode);
    if (auto *error = container.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto role = dh::build::role_name(identity.role);
    if (auto *error = role.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto configuration = dh::build::configuration_name(identity.configuration);
    if (auto *error = configuration.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto platform_name = dh::build::platform_name(identity.platform);
    if (auto *error = platform_name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto identity_text = artifacts::identity_json(identity);
    if (auto *error = identity_text.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    report << "{\n\"schema\":1,\n\"status\":" << json_string(status)
           << ",\n\"engine\":" << json_string(build.label) << ",\n\"mode\":"
           << json_string("Windows x64 / Win64 " + std::string(*config.value_if()) +
                          (format == PackageContainer::Pak       ? " legacy Pak"
                           : format == PackageContainer::IoStore ? " IoStore"
                                                                 : " project default"))
           << ",\n\"requested_container\":" << json_string(*requested_name.value_if())
           << ",\n\"container\":" << *container.value_if() << ",\n\"role\":" << json_string(*role.value_if())
           << ",\n\"configuration\":" << json_string(*configuration.value_if())
           << ",\n\"platform\":" << json_string(*platform_name.value_if())
           << ",\n\"identity\":" << *identity_text.value_if();
    return write_git_workspace(report, workspace);
}

Result<void> write_inventory_files(std::ostream &report, const StageInventory &inventory)
{
    std::string_view separator;
    for (const auto &[path, digest] : inventory.files)
    {
        auto native = platform::path_from_utf8(path);
        if (auto *error = native.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto native_name = platform::path_to_utf8(native.value_if()->make_preferred());
        if (auto *error = native_name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        report << separator << '\n'
               << json_string(*native_name.value_if()) << ':' << json_string(digest.sha256);
        separator = ",";
    }

    return Result<void>::success();
}
} // namespace

Result<ContentReport> write_content_report(const fs::path &output, const dh::ResolvedContentPolicy &selection,
                                           const dh::build::Identity &identity,
                                           const dh::ExpectedPackages &expected,
                                           const StageInventory &inventory,
                                           const dh::PackageReasons &selected,
                                           const dh::PackageComparison &comparison, bool complete)
{
    namespace content = dh::content;
    const auto status = complete ? "complete" : "incomplete";
    const auto &policy = selection.policy;
    const bool map_check = policy.unlisted_maps != content::Severity::Ignore;
    std::ostringstream report;
    auto header = write_content_header(report, selection, identity, inventory, status);
    if (auto *error = header.error_if())
    {
        return Result<ContentReport>::failure(std::move(*error));
    }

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
            auto written = write_finding(report, finding, id, evidence, expected.contains(id), count == 0);
            if (auto *error = written.error_if())
            {
                return Result<ContentReport>::failure(std::move(*error));
            }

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
    auto saved = write_evidence(output / content_report_filename, document);
    if (auto *error = saved.error_if())
    {
        return Result<ContentReport>::failure(std::move(*error));
    }

    auto digest = artifacts::sha256(document);
    if (auto *error = digest.error_if())
    {
        return Result<ContentReport>::failure(std::move(*error));
    }

    result.qualification.report_sha256 = std::move(*digest.value_if());
    result.qualification.explained_unexpected = result.explained.size();
    std::cout << "Content policy @" << selection.name << " (" << status << ", " << decision << "): " << count
              << " finding(s) across " << inventory.packages.size() << " observed package(s). See "
              << content_report_filename << ".\n";
    return Result<ContentReport>::success(std::move(result));
}

Result<void> write_inventory(const fs::path &output, const SelectedPackageBuild &build,
                             const dh::build::Identity &identity, const fs::path &boot_executable,
                             const dh::ExpectedPackages &expected, const StageInventory &inventory,
                             const dh::PackageComparison &comparison, std::string_view status,
                             std::optional<bool> booted, const std::vector<std::string> &errors,
                             const std::optional<std::string> &name, dh::PackageContainer requested,
                             const std::optional<ContentReport> &policy,
                             const std::optional<dh::source_control::GitWorkspace> &workspace)
{
    std::ostringstream report;
    auto header = write_inventory_header(report, build, identity, inventory, status, requested, workspace);
    if (auto *error = header.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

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
        auto path = stage_path(boot_executable);
        if (auto *error = path.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        report << ",\n\"boot_executable\":" << json_string(*path.value_if());
    }

    report << ",\n\"boot_verified\":" << (booted ? (*booted ? "true" : "false") : "null") << ",\n\"files\":{";
    auto files = write_inventory_files(report, inventory);
    if (auto *error = files.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    std::string_view separator;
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
    return write_evidence(output / "inventory.json", report.str());
}
} // namespace dh::unreal_detail
