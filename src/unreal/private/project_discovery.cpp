#include "adapter_internals.hpp"
#include "discovery_internals.hpp"
#include <algorithm>
#include <array>
#include <platform_contracts/bounded_metadata.hpp>
#include <platform_contracts/paths.hpp>

namespace dh::unreal_discovery
{
namespace fs = std::filesystem;
namespace metadata = unreal_target_metadata;
using namespace std::string_view_literals;

std::string lower_ascii(std::string text)
{
    for (auto &ch : text)
    {
        if (ch >= 'A' && ch <= 'Z')
        {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }

    return text;
}

namespace
{
constexpr auto target_suffix = ".Target.cs"sv;

bool empty_array(std::string_view value)
{
    return value.size() >= 2 && value.starts_with('[') && value.ends_with(']') &&
           value.substr(1, value.size() - 2).find_first_not_of(" \r\n\t") == value.npos;
}

Result<bool> populated(const metadata::Fields &descriptor, std::string_view key)
{
    const auto field = descriptor.find(key);
    if (field == descriptor.end())
    {
        return Result<bool>::success(false);
    }

    if (!field->second.starts_with('['))
    {
        return Result<bool>::failure(
            {ErrorCode::InvalidInput, "Expected an array for project field " + std::string(key)});
    }

    return Result<bool>::success(!empty_array(field->second));
}

void add_unresolved_rule(const fs::path &file, ProjectEvidence &evidence)
{
    auto name = platform::path_to_utf8(file);
    evidence.unresolved_rules.push_back(name ? std::move(*name.value_if()) : name.error_if()->message);
}

void read_native_target(const fs::path &file, std::string_view name, ProjectEvidence &evidence)
{
    evidence.kind = UnrealProjectKind::Native;
    const auto target = std::string(name.substr(0, name.size() - target_suffix.size()));
    auto text = platform::read_metadata(file, "Unreal metadata");
    if (!text)
    {
        add_unresolved_rule(file, evidence);
        return;
    }

    const auto rules = metadata::target_rules(*text.value_if(), target);
    if (!rules)
    {
        add_unresolved_rule(file, evidence);
        return;
    }

    evidence.native_targets.push_back({target, file, *rules.value_if()});
}

bool has_indirect_rules(std::string_view name)
{
    return name.ends_with(".automation.csproj") || name.ends_with(".ubtplugin.csproj") ||
           name.ends_with(".uplugin") || name == ".ubtignore";
}

Result<void> inspect_source_entry(const fs::directory_entry &entry, ProjectEvidence &evidence,
                                  std::vector<fs::path> &children, bool &search_children)
{
    std::error_code io;
    const auto status = entry.symlink_status(io);
    if (io)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot inspect Unreal project source: " + io.message()});
    }

    if (fs::is_symlink(status))
    {
        add_unresolved_rule(entry.path(), evidence);
        return Result<void>::success();
    }

    if (fs::is_directory(status))
    {
        children.push_back(entry.path());
        return Result<void>::success();
    }

    if (!fs::is_regular_file(status))
    {
        return Result<void>::success();
    }

    auto name = platform::path_to_utf8(entry.path().filename());
    if (auto *error = name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto folded = lower_ascii(*name.value_if());
    if (has_indirect_rules(folded))
    {
        add_unresolved_rule(entry.path(), evidence);
        search_children = false;
    }

    if (folded.ends_with(".build.cs"))
    {
        // UBT reads target files beside module rules and stops its rules search below them.
        search_children = false;
        evidence.module_rules.push_back(*name.value_if());
    }

    if (folded.ends_with(".cpp") || folded.ends_with(".h") || folded.ends_with(".build.cs"))
    {
        evidence.kind = UnrealProjectKind::Native;
    }

    if (folded.ends_with(".target.cs"))
    {
        read_native_target(entry.path(), *name.value_if(), evidence);
    }

    return Result<void>::success();
}

Result<void> scan_source(const fs::path &directory, ProjectEvidence &evidence)
{
    std::error_code io;
    const auto status = fs::symlink_status(directory, io);
    if (io && io != std::errc::no_such_file_or_directory)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot inspect Unreal Source directory: " + io.message()});
    }

    if (fs::is_symlink(status))
    {
        add_unresolved_rule(directory, evidence);
    }

    if (!fs::exists(status) || fs::is_symlink(status))
    {
        return Result<void>::success();
    }

    bool search_children = true;
    std::vector<fs::path> children;
    const fs::directory_iterator end;
    for (fs::directory_iterator it(directory, io); it != end && !io; it.increment(io))
    {
        auto inspected = inspect_source_entry(*it, evidence, children, search_children);
        if (!inspected)
        {
            return inspected;
        }
    }

    if (io)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot enumerate Unreal Source directory: " + io.message()});
    }

    if (search_children)
    {
        for (const auto &child : children)
        {
            auto inspected = scan_source(child, evidence);
            if (!inspected)
            {
                return inspected;
            }
        }
    }

    return Result<void>::success();
}

Result<bool> project_entry_exists(const fs::path &path)
{
    std::error_code status;
    const bool exists = fs::exists(path, status);
    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot inspect Unreal project paths: " + status.message()});
    }

    return Result<bool>::success(exists);
}

Result<bool> requires_native_check(const metadata::Fields &descriptor, const fs::path &directory)
{
    auto plugins = populated(descriptor, "Plugins");
    if (!plugins || *plugins.value_if())
    {
        return plugins;
    }

    auto plugin_directory = project_entry_exists(directory / "Plugins");
    if (!plugin_directory || *plugin_directory.value_if())
    {
        return plugin_directory;
    }

    const auto disabled = descriptor.find("DisableEnginePluginsByDefault");
    if (disabled != descriptor.end() && disabled->second != "false")
    {
        return Result<bool>::success(true);
    }

    return project_entry_exists(directory / "Config/DefaultCrypto.ini");
}

Result<void> check_descriptor_version(const metadata::Fields &descriptor)
{
    auto version = descriptor.find("FileVersion");
    if (version == descriptor.end())
    {
        version = descriptor.find("ProjectFileVersion");
    }

    constexpr std::array descriptor_versions{"1"sv, "2"sv, "3"sv};
    if (version == descriptor.end() ||
        std::ranges::find(descriptor_versions, version->second) == descriptor_versions.end())
    {
        return Result<void>::failure({ErrorCode::InvalidInput, "Unrecognized .uproject FileVersion"});
    }

    return Result<void>::success();
}

Result<std::string> read_project_descriptor(const fs::path &project)
{
    auto found = unreal_detail::unreal_regular_file(project);
    if (auto *error = found.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    if (project.extension() != unreal_project_extension || !*found.value_if())
    {
        return Result<std::string>::failure(
            {ErrorCode::Unavailable, "Supply an existing .uproject descriptor"});
    }

    return platform::read_metadata(project, "Unreal metadata");
}

Result<metadata::Fields> parse_project_descriptor(std::string_view text)
{
    auto descriptor = metadata::json_fields(text);
    if (!descriptor)
    {
        return descriptor;
    }

    auto valid = check_descriptor_version(*descriptor.value_if());
    if (auto *error = valid.error_if())
    {
        return Result<metadata::Fields>::failure(std::move(*error));
    }

    return descriptor;
}

Result<UnrealProjectKind> descriptor_kind(const metadata::Fields &descriptor)
{
    auto modules = populated(descriptor, "Modules");
    if (auto *error = modules.error_if())
    {
        return Result<UnrealProjectKind>::failure(std::move(*error));
    }

    return Result<UnrealProjectKind>::success(*modules.value_if() ? UnrealProjectKind::Native
                                                                  : UnrealProjectKind::ContentOnly);
}

Result<void> observe_project_settings(ProjectEvidence &evidence, const metadata::Fields &descriptor,
                                      const fs::path &directory)
{
    auto roots = populated(descriptor, "AdditionalRootDirectories");
    if (auto *error = roots.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto plugins = *roots.value_if() ? Result<bool>::success(false)
                                     : populated(descriptor, "AdditionalPluginDirectories");
    if (auto *error = plugins.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*roots.value_if() || *plugins.value_if())
    {
        evidence.blocker = "Resolve the project descriptor's additional roots before selecting a target";
        return Result<void>::success();
    }

    auto generated = project_entry_exists(directory / "Intermediate/Source");
    if (auto *error = generated.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*generated.value_if())
    {
        evidence.blocker =
            "Check the generated rules in Intermediate/Source before selecting a project target";
    }
    else if (evidence.kind == UnrealProjectKind::ContentOnly)
    {
        auto native = requires_native_check(descriptor, directory);
        if (auto *error = native.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*native.value_if())
        {
            evidence.blocker = "Check project plugin or crypto settings for a temporary native target";
        }
    }

    return Result<void>::success();
}

Result<void> scan_extension_rules(ProjectEvidence &evidence, const fs::path &directory)
{
    for (const auto *extension : {"Platforms", "Restricted"})
    {
        const auto folder = directory / extension;
        std::error_code status;
        if (fs::is_directory(folder, status) && !fs::is_empty(folder, status) && !status)
        {
            add_unresolved_rule(folder, evidence);
        }

        if (status && status != std::errc::no_such_file_or_directory)
        {
            return Result<void>::failure(
                {ErrorCode::IoFailure, "Cannot inspect Unreal project extension: " + status.message()});
        }
    }

    return Result<void>::success();
}

Result<void> collect_project_evidence(ProjectEvidence &evidence, const fs::path &project)
{
    auto text = read_project_descriptor(project);
    if (auto *error = text.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto descriptor = parse_project_descriptor(*text.value_if());
    if (auto *error = descriptor.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto kind = descriptor_kind(*descriptor.value_if());
    if (auto *error = kind.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    evidence.kind = *kind.value_if();
    const auto directory = project.parent_path();
    auto source = scan_source(directory / "Source", evidence);
    if (!source)
    {
        return source;
    }

    auto extensions = scan_extension_rules(evidence, directory);
    if (!extensions)
    {
        return extensions;
    }

    return observe_project_settings(evidence, *descriptor.value_if(), directory);
}

} // namespace

UnrealProjectKind project_descriptor_kind(const fs::path &project)
{
    auto text = read_project_descriptor(project);
    if (!text)
    {
        return UnrealProjectKind::Unknown;
    }

    auto fields = parse_project_descriptor(*text.value_if());
    if (!fields)
    {
        return UnrealProjectKind::Unknown;
    }

    auto kind = descriptor_kind(*fields.value_if());
    return kind ? *kind.value_if() : UnrealProjectKind::Unknown;
}

ProjectEvidence inspect_project(const fs::path &project)
{
    ProjectEvidence evidence;
    auto inspected = collect_project_evidence(evidence, project);
    if (auto *error = inspected.error_if())
    {
        auto name = platform::path_to_utf8(project);
        evidence.blocker =
            "Inspect " + (name ? *name.value_if() : std::string("Unreal project")) + ": " + error->message;
    }

    std::ranges::sort(evidence.native_targets, {}, [](const auto &target) { return target.evidence; });
    std::ranges::sort(evidence.unresolved_rules);
    return evidence;
}

} // namespace dh::unreal_discovery

namespace dh
{
namespace fs = std::filesystem;

namespace
{
bool excluded_project_directory(const fs::path &name)
{
    return (!name.empty() && name.native().front() == '.') || name == "Saved" || name == "Intermediate" ||
           name == "Plugins" || name == "out" || name == "Binaries";
}
} // namespace

Result<fs::path> discover_unreal_project(const fs::path &base)
{
    fs::path project;
    std::error_code status;
    const fs::recursive_directory_iterator end;
    for (fs::recursive_directory_iterator it(base, status); it != end && !status; it.increment(status))
    {
        const auto facts = it->status(status);
        if (status)
        {
            break;
        }

        if (fs::is_directory(facts) && excluded_project_directory(it->path().filename()))
        {
            it.disable_recursion_pending();
            continue;
        }

        if (fs::is_regular_file(facts) && it->path().extension() == dh::unreal_project_extension)
        {
            if (!project.empty())
            {
                return Result<fs::path>::failure(
                    {ErrorCode::InvalidInput, "Multiple projects; select --project PATH"});
            }

            project = it->path();
        }
    }

    if (status)
    {
        return Result<fs::path>::failure(
            {ErrorCode::IoFailure, "Cannot enumerate Unreal projects: " + status.message()});
    }

    return Result<fs::path>::success(std::move(project));
}
} // namespace dh
