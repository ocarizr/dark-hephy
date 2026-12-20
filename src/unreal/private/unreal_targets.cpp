#include "darkhephy/unreal/unreal_targets.hpp"
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "unreal_detail.hpp"
#include "unreal_target_metadata.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <ranges>
#include <sstream>
#include <stdexcept>

namespace dh
{
namespace
{
namespace fs = std::filesystem;
namespace metadata = unreal_target_metadata;
using namespace build;
using enum UnrealTargetEligibility;
using namespace std::string_view_literals;

constexpr auto target_suffix = ".Target.cs"sv;
constexpr auto build_version = "Engine/Build/Build.version";
constexpr auto installed_marker = "Engine/Build/InstalledBuild.txt";
constexpr auto installed_ini = "Engine/Config/BaseEngine.ini";
constexpr auto source_solution = "UE5.sln";
constexpr auto ubt_source = "Engine/Source/Programs/UnrealBuildTool";
constexpr auto source_project = "UnrealBuildTool.csproj";
constexpr auto package_editor_configuration = BuildConfiguration::Development;

constexpr std::array build_operations{BuildOperation::Build, BuildOperation::Package};
constexpr std::array configurations{BuildConfiguration::Debug, BuildConfiguration::DebugGame,
                                    BuildConfiguration::Development, BuildConfiguration::Test,
                                    BuildConfiguration::Shipping};
constexpr std::array stock_targets{
    std::pair{BuildRole::Game, "UnrealGame"sv},
    std::pair{BuildRole::Editor, "UnrealEditor"sv},
    std::pair{BuildRole::Client, "UnrealClient"sv},
    std::pair{BuildRole::Server, "UnrealServer"sv},
};

struct NativePlatform
{
    std::string_view name;
    std::string_view architecture;
    std::string_view config_directory;
    std::string_view ubt_registration;
};

NativePlatform native_platform(HostTarget host)
{
    switch (host)
    {
    case HostTarget::Windows:
        return {"Win64", "x64", "Windows", "Platform/Windows/UEBuildWindows.cs"};
    case HostTarget::Linux:
        return {"Linux", "x64", "Linux", "Platform/Linux/UEBuildLinux.cs"};
    case HostTarget::MacOS:
        return {"Mac", "arm64", "Mac", "Platform/Mac/UEBuildMac.cs"};
    }

    throw std::invalid_argument("Unknown Unreal host");
}

struct NativeTarget
{
    std::string name;
    fs::path evidence;
    metadata::TargetRules rules;
};

struct ProjectEvidence
{
    UnrealProjectKind kind = UnrealProjectKind::Unknown;
    std::vector<NativeTarget> native_targets;
    std::vector<std::string> unresolved_rules;
    std::vector<fs::path> module_rules;
    std::string blocker;
};

struct EngineEvidence
{
    UnrealEngineLifecycle lifecycle;
    std::vector<metadata::InstalledVariant> installed_variants;
    std::string blocker;
};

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
        if (folded.ends_with(".automation.csproj") || folded.ends_with(".ubtplugin.csproj") ||
            folded.ends_with(".uplugin") || folded == ".ubtignore")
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

        evidence.kind = UnrealProjectKind::Native;
        const auto target = name.substr(0, name.size() - target_suffix.size());
        try
        {
            const auto rules = metadata::target_rules(metadata::read(entry.path()), target);
            if (!rules)
            {
                evidence.unresolved_rules.push_back(path_utf8(entry.path()));
            }
            else
            {
                evidence.native_targets.push_back({target, entry.path(), *rules});
            }
        }
        catch (const std::runtime_error &)
        {
            evidence.unresolved_rules.push_back(path_utf8(entry.path()));
        }
    }

    if (search_children)
    {
        for (const auto &child : children)
        {
            scan_source(child, evidence);
        }
    }
}

ProjectEvidence inspect_project(const fs::path &project)
{
    ProjectEvidence evidence;
    try
    {
        if (project.extension() != unreal_project_extension || !fs::is_regular_file(project))
        {
            throw std::runtime_error("Supply an existing .uproject descriptor");
        }

        const auto text = metadata::read(project);
        const auto descriptor = metadata::json_fields(text);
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

        evidence.kind =
            populated(descriptor, "Modules") ? UnrealProjectKind::Native : UnrealProjectKind::ContentOnly;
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
                 (populated(descriptor, "Plugins") || fs::exists(directory / "Plugins") ||
                  (descriptor.contains("DisableEnginePluginsByDefault") &&
                   descriptor.at("DisableEnginePluginsByDefault") != "false") ||
                  fs::exists(directory / "Config/DefaultCrypto.ini")))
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

void check_installed_overrides(const fs::path &root, const NativePlatform &platform)
{
    const auto relative = fs::path(platform.config_directory);
    const auto filename = relative.string() + "Engine.ini";
    const std::array overrides{
        root / "Engine/Config/DefaultEngine.ini",
        root / "Engine/Config" / relative / ("Base" + filename),
        root / "Engine/Config" / relative / filename,
        root / "Engine/Platforms" / relative / "Config" / ("Base" + filename),
        root / "Engine/Platforms" / relative / "Config" / filename,
    };
    for (const auto &path : overrides)
    {
        if (fs::is_regular_file(path) && metadata::has_installed_override(metadata::read(path)))
        {
            throw std::runtime_error("Resolve the installed platform override in " + path_utf8(path));
        }
    }
}

std::string read_line(const fs::path &path)
{
    std::ifstream input(path, std::ios::binary);
    std::string line;
    std::getline(input, line);
    if (line.ends_with('\r'))
    {
        line.pop_back();
    }

    return line;
}

bool is_git_object_id(std::string_view text)
{
    constexpr auto hex = "0123456789abcdef"sv;
    return (text.size() == 40 || text.size() == 64) && text.find_first_not_of(hex) == text.npos &&
           text.find_first_not_of('0') != text.npos;
}

std::optional<std::string> git_head_revision(const fs::path &root)
{
    auto git = root / ".git";
    constexpr auto gitdir = "gitdir: "sv;
    constexpr auto ref = "ref: "sv;
    if (fs::is_regular_file(git))
    {
        const auto link = read_line(git);
        if (!link.starts_with(gitdir) || link.size() == gitdir.size())
        {
            return {};
        }

        git = root / from_utf8(std::string_view(link).substr(gitdir.size()));
    }

    const auto head = read_line(git / "HEAD");
    if (is_git_object_id(head))
    {
        return head;
    }

    if (!head.starts_with("ref: refs/") || head.find_first_of("\\: \t", ref.size()) != head.npos)
    {
        return {};
    }

    const auto name = std::string_view(head).substr(ref.size());
    const auto relative = from_utf8(name);
    if (std::ranges::find(relative, fs::path("..")) != relative.end())
    {
        return {};
    }

    const auto common_link = read_line(git / "commondir");
    const auto common = common_link.empty() ? git : git / from_utf8(common_link);
    const auto loose = read_line(common / relative);
    if (is_git_object_id(loose))
    {
        return loose;
    }

    if (fs::exists(common / relative))
    {
        return {};
    }

    std::optional<std::string> revision;
    std::ifstream packed(common / "packed-refs");
    for (std::string line; std::getline(packed, line);)
    {
        std::istringstream row(line);
        std::string hash, entry;
        if (row >> hash >> entry && entry == name)
        {
            if (revision || !is_git_object_id(hash))
            {
                return {};
            }

            revision = hash;
        }
    }

    return revision;
}

std::optional<unsigned> version_component(const metadata::Fields &fields, std::string_view name)
{
    const auto component = fields.find(std::string(name));
    if (component != fields.end())
    {
        unsigned value{};
        const auto *end = component->second.data() + component->second.size();
        const auto parsed = std::from_chars(component->second.data(), end, value);
        if (parsed.ec == std::errc{} && parsed.ptr == end)
        {
            return value;
        }
    }

    return {};
}

std::string missing_tools(const std::vector<std::string> &missing)
{
    std::string result;
    for (const auto &item : missing)
    {
        if (!result.empty())
        {
            result += ". ";
        }

        result += item;
    }

    return result;
}

UnrealEngineLifecycle inspect_lifecycle(const fs::path &root, HostTarget host, const NativePlatform &platform,
                                        const source_control::EngineImport *verified_import = nullptr)
{
    UnrealEngineLifecycle evidence;
    evidence.root = root;
    try
    {
        const auto version = metadata::read(root / build_version);
        const auto fields = metadata::json_fields(version);
        if (!fields.contains("MajorVersion") || fields.at("MajorVersion") != "5")
        {
            throw std::runtime_error(
                "Supply an Unreal 5 engine root with a valid Engine/Build/Build.version");
        }

        evidence.changelist = version_component(fields, "Changelist");
        if (!evidence.changelist)
        {
            throw std::runtime_error("Unreal Build.version does not declare a valid changelist");
        }

        const auto minor = version_component(fields, "MinorVersion");
        const auto patch = version_component(fields, "PatchVersion");
        if (minor && patch)
        {
            evidence.version = environment::Version{5, *minor, *patch};
        }

        if (fs::exists(root / installed_marker))
        {
            if (!fs::is_regular_file(root / installed_marker))
            {
                throw std::runtime_error("Invalid engine InstalledBuild.txt marker");
            }

            evidence.distribution = UnrealBuildDistribution::Installed;
        }
        else if (fs::is_regular_file(root / ubt_source / source_project))
        {
            evidence.distribution = UnrealBuildDistribution::SourceBuilt;
            evidence.source_version = evidence.version;
        }
        else
        {
            throw std::runtime_error("Select an installed engine with InstalledBuild.txt or an Unreal source "
                                     "checkout with UnrealBuildTool.csproj");
        }
    }
    catch (const std::runtime_error &error)
    {
        evidence.metadata_blocker =
            "Inspect Unreal engine metadata in " + path_utf8(root) + ": " + error.what();
        return evidence;
    }

    const bool source = evidence.distribution == UnrealBuildDistribution::SourceBuilt;
    if (source && verified_import)
    {
        evidence.perforce_import = *verified_import;
        evidence.source_revision = verified_import->revision;
    }
    else if (source)
    {
        try
        {
            const auto git = fs::exists(fs::symlink_status(root / ".git"));
            if (source_control::perforce_selected(root, git, true))
            {
                evidence.perforce_import = unreal_detail::inspect_p4_engine(root);
                evidence.source_revision = evidence.perforce_import->revision;
            }
            else if (git)
            {
                evidence.source_revision = git_head_revision(root);
            }
        }
        catch (const fs::filesystem_error &)
        {
            evidence.source_blocker = "Cannot inspect engine source metadata";
        }
        catch (const std::runtime_error &error)
        {
            evidence.source_blocker = error.what();
        }
    }

    if (source)
    {
        const auto generated = host == HostTarget::Windows ? root / source_solution
                               : host == HostTarget::Linux ? root / "Makefile"
                                                           : root / "UE5.xcworkspace";
        if (fs::is_regular_file(generated) || (host == HostTarget::MacOS && fs::is_directory(generated)))
        {
            evidence.project_files = generated;
        }
    }

    const auto file = [](const fs::path &path) { return fs::is_regular_file(path) ? path : fs::path{}; };
    evidence.build_tool = file(unreal_detail::build_tool_path(root));
    evidence.automation_tool = file(unreal_detail::automation_tool_path(root));
    evidence.editor_command = file(unreal_detail::editor_command_path(root, host));
    evidence.editor = file(unreal_detail::editor_path(root, host));
    try
    {
        evidence.dotnet_hosts = unreal_detail::bundled_dotnet_hosts(root, host);
    }
    catch (const fs::filesystem_error &error)
    {
        evidence.metadata_blocker =
            "Inspect bundled .NET in the selected engine. " + std::string(error.what());
    }

    const auto modules = root / "Engine/Binaries" / platform.name / "UnrealEditor.modules";
    if (fs::is_regular_file(modules))
    {
        try
        {
            const auto manifest = metadata::read(modules);
            const auto fields = metadata::json_fields(manifest);
            evidence.editor_build_id = metadata::json_string(fields, "BuildId");
        }
        catch (const std::runtime_error &)
        {
            // Module identity is optional for lifecycle inspection. Recipe matching checks its fingerprint.
        }
    }

    std::ranges::sort(evidence.dotnet_hosts);

    if (!evidence.editor.empty() || !evidence.editor_command.empty())
    {
        evidence.state = UnrealEngineState::EditorAvailable;
    }
    else if (source && evidence.project_files.empty() && evidence.build_tool.empty() &&
             evidence.automation_tool.empty() && evidence.dotnet_hosts.empty())
    {
        evidence.state = UnrealEngineState::Checkout;
    }
    else
    {
        evidence.state = UnrealEngineState::PartiallyPrepared;
    }

    std::vector<std::string> compile;
    std::vector<std::string> package;
    if (evidence.build_tool.empty())
    {
        compile.emplace_back(
            source ? "Generate project files for the selected checkout and verify UnrealBuildTool.dll"
                   : "Restore UnrealBuildTool.dll in the selected engine");
    }

    if (source && !fs::is_regular_file(root / ubt_source / platform.ubt_registration))
    {
        compile.emplace_back("Restore the native UBT platform registration in the selected checkout");
    }

    if (!evidence.metadata_blocker.empty())
    {
        package.push_back(evidence.metadata_blocker);
    }
    else if (evidence.dotnet_hosts.empty())
    {
        const auto action = source ? "Run Unreal Setup for the selected checkout and verify" : "Restore";
        package.emplace_back(std::string(action) + " the bundled .NET host for this platform");
    }
    else if (evidence.dotnet_hosts.size() > 1)
    {
        package.emplace_back("Resolve the ambiguous bundled .NET hosts in the selected engine");
    }

    if (source)
    {
        const auto dotnet = package;
        package.insert(package.end(), compile.begin(), compile.end());
        compile.insert(compile.end(), dotnet.begin(), dotnet.end());
    }

    if (evidence.editor_command.empty())
    {
        const auto action = source ? "Build the Development Editor for this host and verify" : "Restore";
        evidence.launch_blocker =
            std::string(action) + " " + path_utf8(unreal_detail::editor_command_path(root, host).filename());
        package.push_back(evidence.launch_blocker);
    }

    if (evidence.automation_tool.empty())
    {
        package.emplace_back(source ? "Build AutomationTool and verify AutomationTool.dll"
                                    : "Restore AutomationTool.dll in the selected engine");
    }

    evidence.compile_blocker = missing_tools(compile);

    evidence.package_blocker = missing_tools(package);
    return evidence;
}

EngineEvidence inspect_engine(const fs::path &root, HostTarget host, const NativePlatform &platform,
                              const source_control::EngineImport *verified_import)
{
    EngineEvidence evidence;
    evidence.lifecycle = inspect_lifecycle(root, host, platform, verified_import);
    evidence.blocker = evidence.lifecycle.metadata_blocker;
    if (evidence.lifecycle.distribution == UnrealBuildDistribution::Installed)
    {
        try
        {
            check_installed_overrides(root, platform);
            evidence.installed_variants =
                metadata::installed_variants(metadata::read(root / installed_ini), platform.name);
        }
        catch (const std::runtime_error &error)
        {
            evidence.blocker = "Inspect Unreal engine metadata in " + path_utf8(root) + ": " + error.what();
        }
    }

    return evidence;
}

fs::path relative_evidence_path(std::string_view value)
{
    std::string path(value);
    std::ranges::replace(path, '\\', '/');
    const auto relative = from_utf8(path);
    if (relative.empty() || relative.has_root_path() || path.find(':') != path.npos ||
        std::ranges::find(relative, fs::path("..")) != relative.end())
    {
        throw std::runtime_error("Invalid engine-relative evidence path");
    }

    return relative;
}

UnrealTargetCapability result(const BuildSpecification &spec, UnrealTargetEligibility status,
                              std::string reason, std::optional<UnrealDiscoveredTarget> target = {})
{
    return {spec, status, std::move(target), std::move(reason)};
}

std::string join(const std::vector<std::string> &items)
{
    std::string result;
    for (const auto &item : items)
    {
        if (!result.empty())
        {
            result += ", ";
        }

        result += item;
    }

    return result;
}

UnrealTargetCapability check_installed(const BuildSpecification &spec, const EngineEvidence &engine,
                                       const fs::path &root, const NativePlatform &platform,
                                       UnrealProjectKind project)
{
    const auto type =
        project == UnrealProjectKind::Native ? metadata::ProjectType::Code : metadata::ProjectType::Content;
    std::vector<std::string> missing;
    bool unknown_architecture = false;
    for (const auto &row : engine.installed_variants)
    {
        if (row.role != spec.role || row.configuration != spec.configuration ||
            (row.project != metadata::ProjectType::Any && row.project != type &&
             project != UnrealProjectKind::Unknown))
        {
            continue;
        }

        if (row.architecture.empty())
        {
            unknown_architecture = true;
        }

        if (row.architecture != platform.architecture)
        {
            continue;
        }

        if (row.required_file.empty() ||
            fs::is_regular_file(root / relative_evidence_path(row.required_file)))
        {
            return result(spec, Eligible, "InstalledPlatformConfigurations declares the variant");
        }

        missing.push_back(row.required_file);
    }

    if (unknown_architecture)
    {
        return result(spec, Unknown,
                      "InstalledPlatformConfigurations does not identify the required architecture");
    }

    if (!missing.empty())
    {
        return result(spec, Unsupported, "Restore the required installed platform payload: " + join(missing));
    }

    return result(spec, Unsupported,
                  "The installed engine matrix omits this role, configuration, architecture "
                  "or project type. Select an engine distribution that includes the variant");
}

UnrealTargetCapability select_native(const BuildSpecification &spec, const ProjectEvidence &project,
                                     UnrealBuildDistribution distribution)
{
    std::vector<std::string> declared;
    for (const auto &candidate : project.native_targets)
    {
        if (candidate.rules.role == spec.role && (!spec.target || candidate.name == *spec.target))
        {
            declared.push_back(candidate.name);
        }
    }

    if (declared.size() > 1)
    {
        return result(spec, Ambiguous,
                      "Multiple project targets declare this role: " + join(declared) +
                          ". Make the role unique or supply an explicit target binding");
    }

    if (!project.unresolved_rules.empty())
    {
        return result(spec, Unknown,
                      "Read-only inspection could not determine all target roles. Verify: " +
                          join(project.unresolved_rules));
    }

    if (declared.empty())
    {
        if (spec.target)
        {
            return result(spec, Unsupported,
                          "No project target named '" + *spec.target + "' declares the requested role");
        }

        return result(spec, Unsupported, "Declare a project TargetRules class with the requested TargetType");
    }

    const auto &name = declared.front();
    const auto duplicates = std::ranges::count_if(project.native_targets, [&](const auto &candidate) {
        return lower_ascii(candidate.name) == lower_ascii(name);
    });
    if (duplicates > 1)
    {
        return result(spec, Ambiguous, "The project target name has conflicting definitions: " + name);
    }

    const auto target = std::ranges::find_if(project.native_targets,
                                             [&](const auto &candidate) { return candidate.name == name; });
    const auto &rules = target->rules;
    if (distribution == UnrealBuildDistribution::Installed && rules.requires_unique_environment)
    {
        return result(spec, Unsupported,
                      name + " requires a unique build environment. Use a source-built engine");
    }

    if ((!rules.configurations.empty() && !rules.configurations.contains(spec.configuration)) ||
        (!rules.platforms.empty() && !rules.platforms.contains(spec.platform)))
    {
        return result(spec, Unsupported,
                      name + " excludes this configuration or platform in " + path_utf8(target->evidence));
    }

    if (spec.role == BuildRole::Program)
    {
        const auto filename = rules.launch_module.value_or("") + ".Build.cs";
        const auto folded = lower_ascii(filename);
        const auto matches = std::ranges::count_if(
            project.module_rules, [&](const auto &rule) { return lower_ascii(path_utf8(rule)) == folded; });
        if (!rules.launch_module || matches != 1 ||
            std::ranges::find(project.module_rules, fs::path(filename)) == project.module_rules.end())
        {
            return result(spec, Unknown,
                          name + " requires one project build rule for its literal launch module");
        }
    }

    return result(spec, Eligible, "Literal project TargetRules and engine metadata cover the variant",
                  UnrealDiscoveredTarget{target->name, spec.role, target->evidence});
}

std::optional<UnrealDiscoveredTarget> stock_receipt(const fs::path &root, const NativePlatform &platform,
                                                    std::string_view name, BuildRole role,
                                                    BuildConfiguration config, std::string_view changelist)
{
    const auto directory = root / "Engine/Binaries" / platform.name;
    std::string stem(name);
    if (config != BuildConfiguration::Development)
    {
        stem += "-" + std::string(platform.name) + "-" + std::string(configuration_label(config));
    }

    const auto receipt = directory / (stem + ".target");
    if (!fs::is_regular_file(receipt))
    {
        return std::nullopt;
    }

    const auto text = metadata::read(receipt);
    const auto fields = metadata::json_fields(text);
    const auto version = fields.find("Version");
    if (version == fields.end())
    {
        return std::nullopt;
    }

    const auto version_fields = metadata::json_fields(version->second);
    if (!version_fields.contains("Changelist") || version_fields.at("Changelist") != changelist)
    {
        return std::nullopt;
    }

    const auto field = [&](std::string_view key) { return metadata::json_string(fields, key).value_or(""); };
    constexpr auto engine_dir = "$(EngineDir)/"sv;
    const auto launch = field("Launch");
    if (field("TargetName") != name || metadata::role(field("TargetType")) != role ||
        field("Platform") != platform.name || field("Architecture") != platform.architecture ||
        metadata::configuration(field("Configuration")) != config || !launch.starts_with(engine_dir) ||
        !fs::is_regular_file(root / "Engine" / relative_evidence_path(launch.substr(engine_dir.size()))))
    {
        return std::nullopt;
    }

    return UnrealDiscoveredTarget{std::string(name), role, receipt};
}

using StockTargets = std::map<std::pair<BuildRole, BuildConfiguration>, UnrealDiscoveredTarget>;

StockTargets inspect_stock(const fs::path &root, const NativePlatform &platform, std::string_view changelist)
{
    StockTargets stock;
    for (const auto &[role, name] : stock_targets)
    {
        for (const auto config : configurations)
        {
            try
            {
                if (auto target = stock_receipt(root, platform, name, role, config, changelist))
                {
                    stock.emplace(std::pair{role, config}, std::move(*target));
                }
            }
            catch (const std::runtime_error &)
            {
                // Missing, unreadable and uninterpretable receipts cannot establish stock targets.
            }
        }
    }

    return stock;
}

UnrealTargetCapability select_project_target(const BuildSpecification &spec, const ProjectEvidence &project,
                                             const StockTargets &stock, std::string_view stock_name,
                                             UnrealBuildDistribution distribution)
{
    if (!project.blocker.empty())
    {
        return result(spec, Unknown, project.blocker);
    }

    if (project.kind == UnrealProjectKind::Native)
    {
        return select_native(spec, project, distribution);
    }

    if (!project.unresolved_rules.empty())
    {
        return result(spec, Unknown, "Inspect unresolved source: " + join(project.unresolved_rules));
    }

    if (spec.target && *spec.target != stock_name)
    {
        return result(spec, Unsupported,
                      "No stock target named '" + *spec.target + "' declares the requested role");
    }

    const auto target = stock.find({spec.role, spec.configuration});
    if (target == stock.end())
    {
        return result(spec, Unknown,
                      "Find an exact " + std::string(stock_name) +
                          " engine receipt and launch product for this variant");
    }

    return result(spec, Eligible, "Stock target receipt and launch product cover the variant",
                  target->second);
}

UnrealTargetCapability inspect_variant(const BuildSpecification &spec, HostTarget host,
                                       const EngineEvidence &engine, const fs::path &root,
                                       const NativePlatform &platform, const ProjectEvidence &project,
                                       const StockTargets &stock, std::string_view stock_name)
{
    try
    {
        resolve(spec.operation, {spec.role, spec.configuration, spec.platform, spec.target}, host);
    }
    catch (const std::invalid_argument &error)
    {
        return result(spec, Unsupported, error.what());
    }

    try
    {
        if (!engine.blocker.empty())
        {
            return result(spec, Unknown, engine.blocker);
        }

        if (spec.role == BuildRole::Program)
        {
            if (engine.lifecycle.distribution != UnrealBuildDistribution::SourceBuilt)
            {
                return result(spec, Unsupported,
                              "Project Program compilation requires a source-built engine");
            }

            if (project.kind == UnrealProjectKind::ContentOnly && project.blocker.empty() &&
                project.unresolved_rules.empty())
            {
                return result(spec, Unsupported,
                              "Declare a project TargetRules class with TargetType.Program");
            }
        }

        if (engine.lifecycle.distribution == UnrealBuildDistribution::Installed)
        {
            const auto available = check_installed(spec, engine, root, platform, project.kind);
            if (available.eligibility != Eligible)
            {
                return available;
            }
        }

        auto target = select_project_target(spec, project, stock, stock_name, engine.lifecycle.distribution);
        if (target.eligibility != Eligible)
        {
            return target;
        }

        if ((spec.operation == BuildOperation::Build || project.kind == UnrealProjectKind::Native ||
             engine.lifecycle.distribution == UnrealBuildDistribution::SourceBuilt) &&
            !engine.lifecycle.compile_blocker.empty())
        {
            return result(spec, Unknown, engine.lifecycle.compile_blocker);
        }

        if (spec.operation == BuildOperation::Package)
        {
            const BuildSpecification editor{BuildOperation::Build, BuildRole::Editor,
                                            package_editor_configuration, spec.platform};
            if (engine.lifecycle.distribution == UnrealBuildDistribution::Installed)
            {
                const auto available = check_installed(editor, engine, root, platform, project.kind);
                if (available.eligibility != Eligible)
                {
                    return result(spec, available.eligibility,
                                  "Packaging requires a Development Editor for cooking. " +
                                      available.diagnostic);
                }
            }

            if (project.kind == UnrealProjectKind::Native &&
                std::ranges::none_of(project.native_targets, [](const auto &candidate) {
                    return candidate.rules.role == BuildRole::Editor;
                }))
            {
                return result(spec, Unknown,
                              "Verify a Development Editor for cooking or declare a project Editor target");
            }

            const auto editor_target =
                select_project_target(editor, project, stock, "UnrealEditor", engine.lifecycle.distribution);
            if (editor_target.eligibility != Eligible)
            {
                return result(spec, editor_target.eligibility,
                              "Packaging requires a Development Editor for cooking. " +
                                  editor_target.diagnostic);
            }

            if (!engine.lifecycle.package_blocker.empty())
            {
                return result(spec, Unknown, engine.lifecycle.package_blocker);
            }
        }

        return target;
    }
    catch (const std::runtime_error &error)
    {
        return result(spec, Unknown, error.what());
    }
}

std::string describe(const BuildSpecification &spec)
{
    const auto operation = spec.operation == BuildOperation::Package ? "package " : "build ";
    return operation + std::string(role_name(spec.role)) + (spec.target ? " '" + *spec.target + "'" : "") +
           " " + std::string(configuration_name(spec.configuration)) + " for " +
           std::string(platform_name(spec.platform));
}
} // namespace

UnrealEngineLifecycle inspect_unreal_engine(const fs::path &root, HostTarget host)
{
    return inspect_lifecycle(root, host, native_platform(host));
}

std::optional<std::string> UnrealProjectSource::revision() const
{
    return perforce ? perforce->revision() : git_revision;
}

UnrealProjectSource inspect_unreal_project_source(const fs::path &project)
{
    fs::path git;
    try
    {
        if (!fs::is_regular_file(project))
        {
            if (source_control::perforce_selected(project, false))
            {
                return {.perforce =
                            source_control::Snapshot{.diagnostic = "Perforce project descriptor is missing"}};
            }

            return {};
        }

        auto directory = fs::canonical(project).parent_path();
        for (;;)
        {
            if (fs::exists(fs::symlink_status(directory / ".git")))
            {
                git = directory;
                break;
            }

            const auto parent = directory.parent_path();
            if (parent == directory || parent.empty())
            {
                break;
            }

            directory = parent;
        }
    }
    catch (const fs::filesystem_error &)
    {
        return {};
    }

    if (source_control::perforce_selected(project, !git.empty()))
    {
        return {.perforce = source_control::inspect_perforce_project(project)};
    }

    if (const auto *binding = std::getenv("DARKHEPHY_SOURCE");
        binding && std::string_view(binding) == "directory")
    {
        return {};
    }

    try
    {
        return git.empty() ? UnrealProjectSource{}
                           : UnrealProjectSource{.git_revision = git_head_revision(git)};
    }
    catch (const std::runtime_error &)
    {
        return {};
    }
}

std::string_view unreal_distribution_name(UnrealBuildDistribution distribution)
{
    switch (distribution)
    {
    case UnrealBuildDistribution::Installed:
        return "installed";
    case UnrealBuildDistribution::SourceBuilt:
        return "source";
    case UnrealBuildDistribution::Unknown:
        return "unknown";
    }

    throw std::invalid_argument("Unknown Unreal distribution");
}

std::string_view unreal_engine_state_name(UnrealEngineState state)
{
    switch (state)
    {
    case UnrealEngineState::Checkout:
        return "checkout";
    case UnrealEngineState::PartiallyPrepared:
        return "partially_prepared";
    case UnrealEngineState::EditorAvailable:
        return "editor_available";
    case UnrealEngineState::Unknown:
        return "unknown";
    }

    throw std::invalid_argument("Unknown Unreal engine state");
}

UnrealTargetDiscovery discover_unreal_targets(const fs::path &engine_root, const fs::path &project,
                                              HostTarget host, bool source_setup,
                                              const source_control::EngineImport *verified_import)
{
    const auto platform = native_platform(host);
    const auto target_platform = resolve(BuildOperation::Build, {}, host).platform;
    auto engine = inspect_engine(engine_root, host, platform, verified_import);
    const auto project_evidence = inspect_project(project);
    UnrealTargetDiscovery discovery{
        host, engine.lifecycle.distribution, project_evidence.kind, {}, {}, engine.lifecycle};
    if (source_setup && engine.lifecycle.distribution == UnrealBuildDistribution::SourceBuilt &&
        project_evidence.kind == UnrealProjectKind::Native)
    {
        engine.lifecycle.compile_blocker.clear();
        engine.lifecycle.package_blocker.clear();
    }

    for (const auto &target : project_evidence.native_targets)
    {
        if (target.rules.role)
        {
            discovery.targets.push_back({target.name, *target.rules.role, target.evidence});
        }
    }

    const auto stock =
        project_evidence.kind == UnrealProjectKind::ContentOnly && engine.lifecycle.changelist.has_value()
            ? inspect_stock(engine_root, platform, std::to_string(*engine.lifecycle.changelist))
            : StockTargets{};
    for (const auto &entry : stock)
    {
        const auto &target = entry.second;
        if (std::ranges::none_of(discovery.targets,
                                 [&target](const auto &known) { return known.name == target.name; }))
        {
            discovery.targets.push_back(target);
        }
    }

    const auto add_variants = [&](BuildRole role, std::string_view stock_name) {
        for (const auto operation : build_operations)
        {
            for (const auto configuration : configurations)
            {
                BuildSpecification spec{operation, role, configuration, target_platform};
                const auto qualify = [&] {
                    return inspect_variant(spec, host, engine, engine_root, platform, project_evidence, stock,
                                           stock_name);
                };
                discovery.capabilities.push_back(qualify());
                for (const auto &target : discovery.targets)
                {
                    if (target.role == role)
                    {
                        spec.target = target.name;
                        discovery.capabilities.push_back(qualify());
                    }
                }
            }
        }
    };
    for (const auto &[role, stock_name] : stock_targets)
    {
        add_variants(role, stock_name);
    }

    add_variants(BuildRole::Program, {});

    return discovery;
}

UnrealTargetCapability UnrealTargetDiscovery::qualify(const BuildSpecification &request) const
{
    auto capability = result(request, Unknown, "The requested variant has no discovery evidence");
    std::string requested = "Unreal build specification";
    try
    {
        requested = describe(request);
        resolve(request.operation, {request.role, request.configuration, request.platform, request.target},
                host);
        const auto found = std::ranges::find(capabilities, request, &UnrealTargetCapability::specification);
        if (found != capabilities.end())
        {
            capability = *found;
        }
        else if (request.target)
        {
            auto automatic = request;
            automatic.target.reset();
            const auto fallback =
                std::ranges::find(capabilities, automatic, &UnrealTargetCapability::specification);
            if (fallback != capabilities.end() && fallback->eligibility == Unknown)
            {
                capability.diagnostic = fallback->diagnostic;
            }
            else
            {
                capability = result(request, Unsupported,
                                    "No target named '" + *request.target + "' declares the requested role");
            }
        }
    }
    catch (const std::invalid_argument &error)
    {
        capability = result(request, Unsupported, error.what());
    }

    if (capability.eligibility != Eligible)
    {
        std::vector<std::string> alternatives;
        for (const auto &candidate : capabilities)
        {
            if (candidate.specification.operation == request.operation && candidate.eligibility == Eligible &&
                candidate.target)
            {
                auto automatic = candidate.specification;
                automatic.target.reset();
                auto alternative = describe(automatic) + " (" + candidate.target->name + ")";
                if (std::ranges::find(alternatives, alternative) == alternatives.end())
                {
                    alternatives.push_back(std::move(alternative));
                }
            }
        }

        const auto available = alternatives.empty() ? "No eligible alternatives confirmed."
                                                    : "Eligible alternatives: " + join(alternatives) + ".";
        capability.diagnostic = requested + ": " + capability.diagnostic +
                                (capability.diagnostic.ends_with('.') ? " " : ". ") + available;
    }

    return capability;
}
} // namespace dh
