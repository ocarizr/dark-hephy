#include "adapter_internals.hpp"
#include "discovery_internals.hpp"
#include <algorithm>
#include <charconv>
#include <platform_contracts/legacy/paths.hpp>
#include <result/throwing_boundary.hpp>
#include <stdexcept>

namespace dh::unreal_discovery
{
namespace fs = std::filesystem;
namespace metadata = unreal_target_metadata;
using namespace std::string_view_literals;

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

namespace
{
constexpr auto build_version = "Engine/Build/Build.version";
constexpr auto installed_marker = "Engine/Build/InstalledBuild.txt";
constexpr auto source_solution = "UE5.sln";
constexpr auto ubt_source = "Engine/Source/Programs/UnrealBuildTool";
constexpr auto source_project = "UnrealBuildTool.csproj";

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

bool inspect_distribution(UnrealEngineLifecycle &evidence, const fs::path &root)
{
    try
    {
        const auto version = metadata::read(root / build_version);
        const auto fields = dh::legacy::metadata_or_throw(metadata::json_fields(version));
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
        return false;
    }

    return true;
}

void observe_source(UnrealEngineLifecycle &evidence, const source_control::EngineImport *verified_import)
{
    if (verified_import)
    {
        evidence.perforce_import = *verified_import;
        evidence.source_revision = verified_import->revision;
    }
    else if (evidence.inspect_source)
    {
        try
        {
            auto observed = evidence.inspect_source({evidence.root, unreal_detail::pinned_revision()});
            evidence.source_revision = std::move(observed.revision);
            evidence.perforce_import = std::move(observed.perforce_import);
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
}

void inspect_editor_module(UnrealEngineLifecycle &evidence, const fs::path &modules)
{
    if (fs::is_regular_file(modules))
    {
        try
        {
            const auto manifest = metadata::read(modules);
            const auto fields = dh::legacy::metadata_or_throw(metadata::json_fields(manifest));
            evidence.editor_build_id = metadata::json_string(fields, "BuildId");
        }
        catch (const std::runtime_error &)
        {
            // Module identity is optional for lifecycle inspection. Recipe matching checks its fingerprint.
        }
    }
}

void inspect_tool_paths(UnrealEngineLifecycle &evidence, const NativePlatform &platform, HostTarget host,
                        bool source)
{
    const auto &root = evidence.root;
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

    inspect_editor_module(evidence, root / "Engine/Binaries" / platform.name / "UnrealEditor.modules");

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
}

void diagnose_tools(UnrealEngineLifecycle &evidence, const NativePlatform &platform, HostTarget host,
                    bool source)
{
    const auto &root = evidence.root;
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
}

} // namespace

UnrealEngineLifecycle inspect_engine_lifecycle(const fs::path &root, HostTarget host,
                                               const NativePlatform &platform,
                                               const source_control::EngineImport *verified_import,
                                               source_control::InspectEngine inspect_source)
{
    UnrealEngineLifecycle evidence;
    evidence.root = root;
    evidence.inspect_source = inspect_source;
    if (!inspect_distribution(evidence, root))
    {
        return evidence;
    }

    const bool source = evidence.distribution == UnrealBuildDistribution::SourceBuilt;
    if (source)
    {
        observe_source(evidence, verified_import);
    }

    inspect_tool_paths(evidence, platform, host, source);
    diagnose_tools(evidence, platform, host, source);
    return evidence;
}
} // namespace dh::unreal_discovery

namespace
{
struct UnrealPlatform
{
    const char *name;
    const char *editor;
    const char *editor_gui;
    const char *runtime;
    const char *rid;
};

UnrealPlatform unreal_platform(dh::HostTarget target)
{
    switch (target)
    {
    case dh::HostTarget::Windows:
        return {"Win64", "Win64/UnrealEditor-Cmd.exe", "Win64/UnrealEditor.exe", "dotnet.exe", "win-x64"};
    case dh::HostTarget::MacOS:
        return {"Mac", "Mac/UnrealEditor-Cmd", "Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor", "dotnet",
                "mac-arm64"};
    case dh::HostTarget::Linux:
        return {"Linux", "Linux/UnrealEditor-Cmd", "Linux/UnrealEditor", "dotnet", "linux-x64"};
    }

    throw std::logic_error("Unknown Unreal host target");
}

} // namespace

namespace dh
{
namespace fs = std::filesystem;

fs::path unreal_detail::editor_path(const fs::path &root, HostTarget host)
{
    return root / "Engine/Binaries" / unreal_platform(host).editor_gui;
}

fs::path unreal_detail::editor_command_path(const fs::path &root, HostTarget host)
{
    return root / "Engine/Binaries" / unreal_platform(host).editor;
}

fs::path unreal_detail::automation_tool_path(const fs::path &root)
{
    return root / "Engine/Binaries/DotNET/AutomationTool/AutomationTool.dll";
}

fs::path unreal_detail::build_tool_path(const fs::path &root)
{
    return root / "Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll";
}

std::string_view unreal_detail::build_platform_name(HostTarget host)
{
    return unreal_platform(host).name;
}

std::vector<fs::path> unreal_detail::bundled_dotnet_hosts(const fs::path &root, HostTarget host)
{
    const auto platform = unreal_platform(host);
    const auto bundled = root / "Engine/Binaries/ThirdParty/DotNet";
    std::vector<fs::path> hosts;
    if (fs::is_directory(bundled))
    {
        for (const auto &file : fs::recursive_directory_iterator(bundled))
        {
            const auto directory = file.path().parent_path().filename();
            const bool legacy_windows = host == HostTarget::Windows && directory == "windows";
            if (file.path().filename() == platform.runtime && (directory == platform.rid || legacy_windows) &&
                file.is_regular_file())
            {
                hosts.push_back(file.path());
            }
        }
    }

    return hosts;
}

UnrealTools locate(const fs::path &root, HostTarget host)
{
    auto editor = unreal_detail::editor_command_path(root, host);
    auto automation = unreal_detail::automation_tool_path(root);
    auto dotnet = unreal_detail::bundled_dotnet_hosts(root, host);
    if (dotnet.size() > 1)
    {
        throw std::runtime_error("Ambiguous bundled .NET runtime");
    }

    if (!fs::is_regular_file(editor) || !fs::is_regular_file(automation) || dotnet.empty())
    {
        throw std::runtime_error("Incomplete Unreal installation: " + root.string());
    }

    return {std::move(editor), std::move(dotnet.front()), std::move(automation), root};
}

UnrealTools locate_program_tools(const fs::path &root, HostTarget host)
{
    auto dotnet = unreal_detail::bundled_dotnet_hosts(root, host);
    if (dotnet.size() != 1 || !fs::is_regular_file(unreal_detail::build_tool_path(root)))
    {
        throw std::runtime_error("Program compilation requires UnrealBuildTool and one bundled .NET host");
    }

    return {{}, std::move(dotnet.front()), {}, root};
}

UnrealEngineLifecycle inspect_unreal_engine(const fs::path &root, HostTarget host,
                                            source_control::InspectEngine inspect_source)
{
    return unreal_discovery::inspect_engine_lifecycle(root, host, unreal_discovery::native_platform(host),
                                                      nullptr, inspect_source);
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
} // namespace dh
