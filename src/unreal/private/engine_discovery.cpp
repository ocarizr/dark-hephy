#include "adapter_internals.hpp"
#include "discovery_internals.hpp"
#include <algorithm>
#include <charconv>
#include <platform_contracts/bounded_metadata.hpp>
#include <platform_contracts/paths.hpp>

namespace dh::unreal_discovery
{
namespace fs = std::filesystem;
namespace metadata = unreal_target_metadata;
using namespace std::string_view_literals;

Result<NativePlatform> native_platform(HostTarget host)
{
    switch (host)
    {
    case HostTarget::Windows:
        return Result<NativePlatform>::success(
            NativePlatform{"Win64", "x64", "Windows", "Platform/Windows/UEBuildWindows.cs"});
    case HostTarget::Linux:
        return Result<NativePlatform>::success(
            NativePlatform{"Linux", "x64", "Linux", "Platform/Linux/UEBuildLinux.cs"});
    case HostTarget::MacOS:
        return Result<NativePlatform>::success(
            NativePlatform{"Mac", "arm64", "Mac", "Platform/Mac/UEBuildMac.cs"});
    }

    return Result<NativePlatform>::failure({ErrorCode::InvalidInput, "Unknown Unreal host"});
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

Result<void> classify_distribution(UnrealEngineLifecycle &evidence, const fs::path &root)
{
    std::error_code status;
    const auto marker = fs::status(root / installed_marker, status);
    if (status && status != std::errc::no_such_file_or_directory)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot inspect InstalledBuild.txt: " + status.message()});
    }

    if (fs::exists(marker))
    {
        if (!fs::is_regular_file(marker))
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure, "Invalid engine InstalledBuild.txt marker"});
        }

        evidence.distribution = UnrealBuildDistribution::Installed;
        return Result<void>::success();
    }

    auto found = unreal_detail::unreal_regular_file(root / ubt_source / source_project);
    if (auto *error = found.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!*found.value_if())
    {
        return Result<void>::failure(
            {ErrorCode::Unavailable, "Select an installed engine with InstalledBuild.txt or an Unreal source "
                                     "checkout with UnrealBuildTool.csproj"});
    }

    evidence.distribution = UnrealBuildDistribution::SourceBuilt;
    evidence.source_version = evidence.version;
    return Result<void>::success();
}

Result<void> inspect_distribution(UnrealEngineLifecycle &evidence, const fs::path &root)
{
    auto version = platform::read_metadata(root / build_version, "Unreal metadata");
    if (auto *error = version.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto parsed = metadata::json_fields(*version.value_if());
    if (auto *error = parsed.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &fields = *parsed.value_if();
    const auto major = fields.find("MajorVersion");
    if (major == fields.end() || major->second != "5")
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure,
             "Supply an Unreal 5 engine root with a valid Engine/Build/Build.version"});
    }

    evidence.changelist = version_component(fields, "Changelist");
    if (!evidence.changelist)
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "Unreal Build.version does not declare a valid changelist"});
    }

    const auto minor = version_component(fields, "MinorVersion");
    const auto patch = version_component(fields, "PatchVersion");
    if (minor && patch)
    {
        evidence.version = environment::Version{5, *minor, *patch};
    }

    return classify_distribution(evidence, root);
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
        auto observed = evidence.inspect_source({evidence.root, unreal_detail::pinned_revision()});
        if (auto *error = observed.error_if())
        {
            evidence.source_blocker = std::move(error->message);
            return;
        }

        evidence.source_revision = std::move(observed.value_if()->revision);
        evidence.perforce_import = std::move(observed.value_if()->perforce_import);
    }
}

void inspect_editor_module(UnrealEngineLifecycle &evidence, const fs::path &modules)
{
    // Module identity is optional for lifecycle inspection. Recipe matching checks its fingerprint.
    auto manifest = platform::read_metadata(modules, "Unreal metadata");
    if (manifest)
    {
        auto fields = metadata::json_fields(*manifest.value_if());
        if (fields)
        {
            evidence.editor_build_id = metadata::json_string(*fields.value_if(), "BuildId");
        }
    }
}

void inspect_generated_project(UnrealEngineLifecycle &evidence, HostTarget host, bool source)
{
    const auto &root = evidence.root;
    if (source)
    {
        const auto generated = host == HostTarget::Windows ? root / source_solution
                               : host == HostTarget::Linux ? root / "Makefile"
                                                           : root / "UE5.xcworkspace";
        std::error_code status;
        const auto facts = fs::status(generated, status);
        if (fs::is_regular_file(facts) || (host == HostTarget::MacOS && fs::is_directory(facts)))
        {
            evidence.project_files = generated;
        }
        else if (status && status != std::errc::no_such_file_or_directory)
        {
            evidence.metadata_blocker = "Cannot inspect generated Unreal project files: " + status.message();
        }
    }
}

void inspect_tool_paths(UnrealEngineLifecycle &evidence, const NativePlatform &platform, HostTarget host,
                        bool source)
{
    const auto &root = evidence.root;
    inspect_generated_project(evidence, host, source);

    const auto file = [&evidence](const fs::path &path) {
        auto found = unreal_detail::unreal_regular_file(path);
        if (auto *error = found.error_if())
        {
            if (evidence.metadata_blocker.empty())
            {
                evidence.metadata_blocker = std::move(error->message);
            }

            return fs::path{};
        }

        return *found.value_if() ? path : fs::path{};
    };
    evidence.build_tool = file(unreal_detail::build_tool_path(root));
    evidence.automation_tool = file(unreal_detail::automation_tool_path(root));
    evidence.editor_command = file(unreal_detail::editor_command_path(root, host));
    evidence.editor = file(unreal_detail::editor_path(root, host));
    auto dotnet = unreal_detail::bundled_dotnet_hosts(root, host);
    if (auto *error = dotnet.error_if())
    {
        evidence.metadata_blocker = "Inspect bundled .NET in the selected engine. " + error->message;
    }
    else
    {
        evidence.dotnet_hosts = std::move(*dotnet.value_if());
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

void diagnose_registration(const fs::path &root, const NativePlatform &platform, bool source,
                           std::vector<std::string> &compile)
{
    if (source)
    {
        auto registered = unreal_detail::unreal_regular_file(root / ubt_source / platform.ubt_registration);
        if (auto *error = registered.error_if())
        {
            compile.emplace_back(std::move(error->message));
        }
        else if (!*registered.value_if())
        {
            compile.emplace_back("Restore the native UBT platform registration in the selected checkout");
        }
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

    diagnose_registration(root, platform, source, compile);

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
        auto filename = platform::path_to_utf8(unreal_detail::editor_command_path(root, host).filename());
        evidence.launch_blocker =
            std::string(action) + " " + (filename ? *filename.value_if() : filename.error_if()->message);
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
    auto distribution = inspect_distribution(evidence, root);
    if (auto *error = distribution.error_if())
    {
        const auto name = dh::platform::path_to_utf8(root);
        evidence.metadata_blocker = "Inspect Unreal engine metadata in " +
                                    (name ? *name.value_if() : std::string("selected root")) + ": " +
                                    error->message;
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

std::optional<UnrealPlatform> unreal_platform(dh::HostTarget target)
{
    switch (target)
    {
    case dh::HostTarget::Windows:
        return UnrealPlatform{"Win64", "Win64/UnrealEditor-Cmd.exe", "Win64/UnrealEditor.exe", "dotnet.exe",
                              "win-x64"};
    case dh::HostTarget::MacOS:
        return UnrealPlatform{"Mac", "Mac/UnrealEditor-Cmd",
                              "Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor", "dotnet", "mac-arm64"};
    case dh::HostTarget::Linux:
        return UnrealPlatform{"Linux", "Linux/UnrealEditor-Cmd", "Linux/UnrealEditor", "dotnet", "linux-x64"};
    }

    return std::nullopt;
}

} // namespace

namespace dh
{
namespace fs = std::filesystem;

fs::path unreal_detail::editor_path(const fs::path &root, HostTarget host)
{
    const auto platform = unreal_platform(host);
    return platform ? root / "Engine/Binaries" / platform->editor_gui : fs::path{};
}

fs::path unreal_detail::editor_command_path(const fs::path &root, HostTarget host)
{
    const auto platform = unreal_platform(host);
    return platform ? root / "Engine/Binaries" / platform->editor : fs::path{};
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
    const auto platform = unreal_platform(host);
    return platform ? std::string_view(platform->name) : std::string_view{};
}

Result<std::vector<fs::path>> unreal_detail::bundled_dotnet_hosts(const fs::path &root, HostTarget host)
{
    const auto platform = unreal_platform(host);
    if (!platform)
    {
        return Result<std::vector<fs::path>>::failure(
            {ErrorCode::InvalidInput, "Unknown Unreal host target"});
    }

    const auto bundled = root / "Engine/Binaries/ThirdParty/DotNet";
    std::vector<fs::path> hosts;
    std::error_code status;
    if (fs::is_directory(bundled, status))
    {
        const fs::recursive_directory_iterator end;
        for (fs::recursive_directory_iterator file(bundled, status); file != end && !status;
             file.increment(status))
        {
            const auto directory = file->path().parent_path().filename();
            const bool legacy_windows = host == HostTarget::Windows && directory == "windows";
            if (file->path().filename() == platform->runtime &&
                (directory == platform->rid || legacy_windows) && file->is_regular_file(status))
            {
                hosts.push_back(file->path());
            }

            if (status)
            {
                break;
            }
        }
    }

    if (status && status != std::errc::no_such_file_or_directory)
    {
        return Result<std::vector<fs::path>>::failure(
            {ErrorCode::IoFailure, "Cannot inspect the Unreal bundled .NET runtime: " + status.message()});
    }

    return Result<std::vector<fs::path>>::success(std::move(hosts));
}

Result<bool> unreal_detail::unreal_regular_file(const fs::path &path)
{
    std::error_code status;
    const bool file = fs::is_regular_file(path, status);
    if (status && status != std::errc::no_such_file_or_directory)
    {
        auto name = platform::path_to_utf8(path);
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot inspect Unreal file " +
                                       (name ? *name.value_if() : std::string("path")) + ": " +
                                       status.message()});
    }

    return Result<bool>::success(file);
}

Result<UnrealTools> locate(const fs::path &root, HostTarget host)
{
    auto editor = unreal_detail::editor_command_path(root, host);
    auto automation = unreal_detail::automation_tool_path(root);
    auto dotnet = unreal_detail::bundled_dotnet_hosts(root, host);
    if (auto *error = dotnet.error_if())
    {
        return Result<UnrealTools>::failure(std::move(*error));
    }

    if (dotnet.value_if()->size() > 1)
    {
        return Result<UnrealTools>::failure({ErrorCode::Unavailable, "Ambiguous bundled .NET runtime"});
    }

    auto found_editor = unreal_detail::unreal_regular_file(editor);
    auto found_automation = unreal_detail::unreal_regular_file(automation);
    for (auto *found : {&found_editor, &found_automation})
    {
        if (auto *error = found->error_if())
        {
            return Result<UnrealTools>::failure(std::move(*error));
        }
    }

    if (!*found_editor.value_if() || !*found_automation.value_if() || dotnet.value_if()->empty())
    {
        auto name = platform::path_to_utf8(root);
        return Result<UnrealTools>::failure(
            {ErrorCode::Unavailable, name ? "Incomplete Unreal installation: " + *name.value_if()
                                          : "Incomplete Unreal installation"});
    }

    return Result<UnrealTools>::success(
        UnrealTools{std::move(editor), std::move(dotnet.value_if()->front()), std::move(automation), root});
}

Result<UnrealTools> locate_program_tools(const fs::path &root, HostTarget host)
{
    auto dotnet = unreal_detail::bundled_dotnet_hosts(root, host);
    if (auto *error = dotnet.error_if())
    {
        return Result<UnrealTools>::failure(std::move(*error));
    }

    auto build_tool = unreal_detail::unreal_regular_file(unreal_detail::build_tool_path(root));
    if (auto *error = build_tool.error_if())
    {
        return Result<UnrealTools>::failure(std::move(*error));
    }

    if (dotnet.value_if()->size() != 1 || !*build_tool.value_if())
    {
        return Result<UnrealTools>::failure(
            {ErrorCode::Unavailable,
             "Program compilation requires UnrealBuildTool and one bundled .NET host"});
    }

    return Result<UnrealTools>::success(UnrealTools{{}, std::move(dotnet.value_if()->front()), {}, root});
}

UnrealEngineLifecycle inspect_unreal_engine(const fs::path &root, HostTarget host,
                                            source_control::InspectEngine inspect_source)
{
    auto platform = unreal_discovery::native_platform(host);
    if (auto *error = platform.error_if())
    {
        UnrealEngineLifecycle evidence;
        evidence.root = root;
        evidence.metadata_blocker = std::move(error->message);
        return evidence;
    }

    return unreal_discovery::inspect_engine_lifecycle(root, host, *platform.value_if(), nullptr,
                                                      inspect_source);
}

Result<std::string_view> unreal_distribution_name(UnrealBuildDistribution distribution)
{
    switch (distribution)
    {
    case UnrealBuildDistribution::Installed:
        return Result<std::string_view>::success("installed");
    case UnrealBuildDistribution::SourceBuilt:
        return Result<std::string_view>::success("source");
    case UnrealBuildDistribution::Unknown:
        return Result<std::string_view>::success("unknown");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidInput, "Unknown Unreal distribution"});
}

Result<std::string_view> unreal_engine_state_name(UnrealEngineState state)
{
    switch (state)
    {
    case UnrealEngineState::Checkout:
        return Result<std::string_view>::success("checkout");
    case UnrealEngineState::PartiallyPrepared:
        return Result<std::string_view>::success("partially_prepared");
    case UnrealEngineState::EditorAvailable:
        return Result<std::string_view>::success("editor_available");
    case UnrealEngineState::Unknown:
        return Result<std::string_view>::success("unknown");
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidInput, "Unknown Unreal engine state"});
}
} // namespace dh
