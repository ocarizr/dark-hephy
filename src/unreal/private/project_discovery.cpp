#include "discovery_internals.hpp"
#include <algorithm>
#include <array>
#include <platform_contracts/legacy/paths.hpp>
#include <result/throwing_boundary.hpp>
#include <stdexcept>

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

bool populated(const metadata::Fields &descriptor, std::string_view key)
{
    const auto field = descriptor.find(key);
    if (field == descriptor.end())
    {
        return false;
    }

    if (!field->second.starts_with('['))
    {
        throw std::runtime_error("Expected an array for project field " + std::string(key));
    }

    return !empty_array(field->second);
}

void read_native_target(const fs::path &file, std::string_view name, ProjectEvidence &evidence)
{
    evidence.kind = UnrealProjectKind::Native;
    const auto target = std::string(name.substr(0, name.size() - target_suffix.size()));
    try
    {
        const auto rules = metadata::target_rules(metadata::read(file), target);
        if (!rules)
        {
            evidence.unresolved_rules.push_back(path_utf8(file));
        }
        else
        {
            evidence.native_targets.push_back({target, file, *rules});
        }
    }
    catch (const std::runtime_error &)
    {
        evidence.unresolved_rules.push_back(path_utf8(file));
    }
}

bool has_indirect_rules(std::string_view name)
{
    return name.ends_with(".automation.csproj") || name.ends_with(".ubtplugin.csproj") ||
           name.ends_with(".uplugin") || name == ".ubtignore";
}

void scan_source(const fs::path &directory, ProjectEvidence &evidence)
{
    if (!fs::exists(directory))
    {
        return;
    }

    if (fs::is_symlink(directory))
    {
        evidence.unresolved_rules.push_back(path_utf8(directory));
        return;
    }

    bool search_children = true;
    std::vector<fs::path> children;
    for (const auto &entry : fs::directory_iterator(directory))
    {
        if (entry.is_symlink())
        {
            evidence.unresolved_rules.push_back(path_utf8(entry.path()));
            continue;
        }

        if (entry.is_directory())
        {
            children.push_back(entry.path());
            continue;
        }

        if (!entry.is_regular_file())
        {
            continue;
        }

        const auto name = path_utf8(entry.path().filename());
        const auto folded = lower_ascii(name);
        if (has_indirect_rules(folded))
        {
            evidence.unresolved_rules.push_back(path_utf8(entry.path()));
            search_children = false;
        }

        if (folded.ends_with(".build.cs"))
        {
            // UBT reads target files beside module rules and stops its rules search below them.
            search_children = false;
            evidence.module_rules.push_back(entry.path().filename());
        }

        if (folded.ends_with(".cpp") || folded.ends_with(".h") || folded.ends_with(".build.cs"))
        {
            evidence.kind = UnrealProjectKind::Native;
        }

        if (!folded.ends_with(".target.cs"))
        {
            continue;
        }

        read_native_target(entry.path(), name, evidence);
    }

    if (search_children)
    {
        for (const auto &child : children)
        {
            scan_source(child, evidence);
        }
    }
}

bool requires_native_check(const metadata::Fields &descriptor, const fs::path &directory)
{
    return populated(descriptor, "Plugins") || fs::exists(directory / "Plugins") ||
           (descriptor.contains("DisableEnginePluginsByDefault") &&
            descriptor.at("DisableEnginePluginsByDefault") != "false") ||
           fs::exists(directory / "Config/DefaultCrypto.ini");
}

void check_descriptor_version(const metadata::Fields &descriptor)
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
        throw std::runtime_error("Unrecognized .uproject FileVersion");
    }
}

std::string read_project_descriptor(const fs::path &project)
{
    if (project.extension() != unreal_project_extension || !fs::is_regular_file(project))
    {
        throw std::runtime_error("Supply an existing .uproject descriptor");
    }

    return metadata::read(project);
}

metadata::Fields parse_project_descriptor(std::string_view text)
{
    auto descriptor = dh::legacy::metadata_or_throw(metadata::json_fields(text));
    check_descriptor_version(descriptor);
    return descriptor;
}

UnrealProjectKind descriptor_kind(const metadata::Fields &descriptor)
{
    return populated(descriptor, "Modules") ? UnrealProjectKind::Native : UnrealProjectKind::ContentOnly;
}

} // namespace

UnrealProjectKind project_descriptor_kind(const fs::path &project)
{
    try
    {
        const auto text = read_project_descriptor(project);
        return descriptor_kind(parse_project_descriptor(text));
    }
    catch (const std::runtime_error &)
    {
        return UnrealProjectKind::Unknown;
    }
}

ProjectEvidence inspect_project(const fs::path &project)
{
    ProjectEvidence evidence;
    try
    {
        const auto text = read_project_descriptor(project);
        const auto descriptor = parse_project_descriptor(text);
        evidence.kind = descriptor_kind(descriptor);
        const auto directory = project.parent_path();
        scan_source(directory / "Source", evidence);
        for (const auto extension : {"Platforms", "Restricted"})
        {
            const auto folder = directory / extension;
            if (fs::is_directory(folder) && !fs::is_empty(folder))
            {
                evidence.unresolved_rules.push_back(path_utf8(folder));
            }
        }

        if (populated(descriptor, "AdditionalRootDirectories") ||
            populated(descriptor, "AdditionalPluginDirectories"))
        {
            evidence.blocker = "Resolve the project descriptor's additional roots before selecting a target";
        }
        else if (fs::exists(directory / "Intermediate/Source"))
        {
            evidence.blocker =
                "Check the generated rules in Intermediate/Source before selecting a project target";
        }
        else if (evidence.kind == UnrealProjectKind::ContentOnly &&
                 requires_native_check(descriptor, directory))
        {
            evidence.blocker = "Check project plugin or crypto settings for a temporary native target";
        }
    }
    catch (const std::runtime_error &error)
    {
        evidence.blocker = "Inspect " + path_utf8(project) + ": " + error.what();
    }

    std::ranges::sort(evidence.native_targets, {}, [](const auto &target) { return target.evidence; });
    std::ranges::sort(evidence.unresolved_rules);
    return evidence;
}

} // namespace dh::unreal_discovery

namespace dh
{
namespace fs = std::filesystem;

fs::path discover_unreal_project(const fs::path &base)
{
    fs::path project;
    for (auto it = fs::recursive_directory_iterator(base); it != fs::recursive_directory_iterator(); ++it)
    {
        auto name = it->path().filename().string();
        if (it->is_directory() && (name.starts_with(".") || name == "Saved" || name == "Intermediate" ||
                                   name == "Plugins" || name == "out" || name == "Binaries"))
        {
            it.disable_recursion_pending();
            continue;
        }

        if (it->is_regular_file() && it->path().extension() == dh::unreal_project_extension)
        {
            if (!project.empty())
            {
                throw std::invalid_argument("Multiple projects; select --project PATH");
            }

            project = it->path();
        }
    }

    return project;
}
} // namespace dh
