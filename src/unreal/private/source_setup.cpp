#include "adapter_internals.hpp"
#include <algorithm>
#include <models/legacy/host_target.hpp>
#include <platform_contracts/paths.hpp>
#include <stdexcept>
#include <unreal/environment.hpp>

namespace dh
{
namespace fs = std::filesystem;

namespace
{
constexpr auto batch_directory = "Engine/Build/BatchFiles";
constexpr auto win_binaries = "Engine/Binaries/Win64";
constexpr auto git_dependencies = "Engine/Binaries/DotNET/GitDependencies/win-x64/GitDependencies.exe";
constexpr auto win_registration = "Engine/Source/Programs/UnrealBuildTool/Platform/Windows/UEBuildWindows.cs";

Result<bool> dotnet_sdk_available(const fs::path &host)
{
    const auto sdk = host.parent_path() / "sdk";
    auto executable = unreal_detail::unreal_nonempty_file(host);
    if (!executable || !*executable.value_if())
    {
        return executable;
    }

    std::error_code status;
    if (!fs::is_directory(sdk, status))
    {
        if (status && status != std::errc::no_such_file_or_directory)
        {
            return Result<bool>::failure(
                {ErrorCode::IoFailure, "Cannot inspect Unreal SDK directory: " + status.message()});
        }

        return Result<bool>::success(false);
    }

    const fs::directory_iterator end;
    for (fs::directory_iterator it(sdk, status); it != end && !status; it.increment(status))
    {
        auto found = unreal_detail::unreal_nonempty_file(it->path() / "dotnet.dll");
        if (!found || *found.value_if())
        {
            return found;
        }
    }

    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot enumerate Unreal SDK directory: " + status.message()});
    }

    return Result<bool>::success(false);
}

} // namespace

namespace
{
struct ScriptAssemblies
{
    bool core = false;
    bool windows = false;

    Result<void> observe(const fs::path &path)
    {
        const auto directory = path.parent_path().parent_path().filename();
        const bool core_candidate =
            directory == "Scripts" && path.filename() == "AutomationScripts.Automation.dll";
        const bool windows_candidate =
            (directory == "Windows" || directory == "Win") && path.filename() == "Win.Automation.dll";
        if (!core_candidate && !windows_candidate)
        {
            return Result<void>::success();
        }

        auto found = unreal_detail::unreal_nonempty_file(path);
        if (auto *error = found.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        core |= *found.value_if() && core_candidate;
        windows |= *found.value_if() && windows_candidate;
        return Result<void>::success();
    }
};
} // namespace

Result<bool> unreal_detail::automation_scripts_available(const fs::path &automation)
{
    const auto scripts = automation.parent_path() / "AutomationScripts";
    auto available = unreal_nonempty_file(automation);
    if (!available || !*available.value_if())
    {
        return available;
    }

    std::error_code status;
    if (!fs::is_directory(scripts, status))
    {
        if (status && status != std::errc::no_such_file_or_directory)
        {
            return Result<bool>::failure(
                {ErrorCode::IoFailure, "Cannot inspect Unreal automation scripts: " + status.message()});
        }

        return Result<bool>::success(false);
    }

    ScriptAssemblies assemblies;
    const fs::recursive_directory_iterator end;
    for (fs::recursive_directory_iterator it(scripts, status); it != end && !status; it.increment(status))
    {
        auto checked = assemblies.observe(it->path());
        if (auto *error = checked.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        if (assemblies.core && assemblies.windows)
        {
            return Result<bool>::success(true);
        }
    }

    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot enumerate Unreal automation scripts: " + status.message()});
    }

    return Result<bool>::success(false);
}

bool supports_unreal_source_setup(HostTarget host)
{
    return current_host_target() == HostTarget::Windows && host == HostTarget::Windows;
}

namespace
{
bool inspect_build_prerequisites(const UnrealEngineLifecycle &engine, bool qualified_recipe, bool package,
                                 UnrealSourcePreparation &result, const auto &add)
{
    const auto &root = engine.root;
    const auto batch = root / batch_directory;
    auto registration = unreal_detail::unreal_regular_file(root / win_registration);
    if (auto *error = registration.error_if())
    {
        result.blocker = std::move(error->message);
        return false;
    }

    if (!*registration.value_if())
    {
        result.blocker = "Restore the native Win64 UBT platform registration in the selected checkout";
        return false;
    }

    if (engine.dotnet_hosts.size() > 1)
    {
        result.blocker = "Resolve the ambiguous bundled .NET hosts in the selected checkout";
        return false;
    }

    using namespace unreal_requirements;
    using environment::RequirementKind;
    const auto missing = [&](RequirementKind kind, const char *name) {
        return observe_unreal_source_requirement(engine, {kind, name}, {}).state ==
               environment::ObservationState::missing;
    };
    auto dotnet = engine.dotnet_hosts.empty() ? Result<bool>::success(false)
                                              : dotnet_sdk_available(engine.dotnet_hosts.front());
    if (auto *error = dotnet.error_if())
    {
        result.blocker = std::move(error->message);
        return false;
    }

    if (!*dotnet.value_if() ||
        (qualified_recipe && (missing(RequirementKind::tool, unreal_source_dependencies) ||
                              missing(RequirementKind::runtime, unreal_dotnet_runtime) ||
                              (package && missing(RequirementKind::runtime, unreal_dotnet_desktop)))))
    {
        add(unreal_source_dependencies, root / git_dependencies, {},
            {unreal_dotnet, unreal_dotnet_runtime, unreal_dotnet_desktop});
    }

    auto build_tool = unreal_detail::unreal_nonempty_file(engine.build_tool);
    if (auto *error = build_tool.error_if())
    {
        result.blocker = std::move(error->message);
        return false;
    }

    if (!*build_tool.value_if())
    {
        add("unreal_build_tool", batch / "BuildUBT.bat", {"quiet"});
    }

    return true;
}
} // namespace

namespace
{
Result<void> inspect_package_tools(const fs::path &binaries, const auto &build_target)
{
    auto pak = unreal_detail::unreal_nonempty_file(binaries / "UnrealPak.exe");
    auto bootstrap =
        unreal_detail::unreal_nonempty_file(binaries / "BootstrapPackagedGame-Win64-Shipping.exe");
    for (auto *file : {&pak, &bootstrap})
    {
        if (auto *error = file->error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    if (!*pak.value_if())
    {
        build_target("unreal_pak", "UnrealPak");
    }

    if (!*bootstrap.value_if())
    {
        build_target("unreal_bootstrap_packaged_game", "BootstrapPackagedGame", "Shipping");
    }

    return Result<void>::success();
}

Result<void> inspect_target_prerequisites(const UnrealEngineLifecycle &engine, bool automation,
                                          bool build_editor, bool build_shader_worker, bool package,
                                          const auto &add)
{
    const auto binaries = engine.root / win_binaries;
    const auto batch = engine.root / batch_directory;
    const auto build_target = [&](std::string name, std::string target,
                                  std::string configuration = "Development") {
        add(std::move(name), batch / "Build.bat",
            {std::move(target), "Win64", std::move(configuration), "-WaitMutex"});
    };
    if (automation)
    {
        auto scripts = unreal_detail::automation_scripts_available(engine.automation_tool);
        if (auto *error = scripts.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (!*scripts.value_if())
        {
            add(unreal_requirements::unreal_automation_tool, batch / "RunUAT.bat", {"-List"},
                {unreal_requirements::unreal_automation_scripts});
        }
    }

    if (build_editor)
    {
        build_target("unreal_editor", "UnrealEditor");
    }

    if (build_shader_worker)
    {
        build_target("unreal_shader_compile_worker", "ShaderCompileWorker");
    }

    if (package)
    {
        return inspect_package_tools(binaries, build_target);
    }

    return Result<void>::success();
}

struct SourceSetupNeeds
{
    bool build;
    bool requires_editor;
    bool automation;
    bool build_editor;
    bool build_shader_worker;
    bool package;
    bool qualified_recipe;
};

Result<SourceSetupNeeds> source_setup_needs(const UnrealEngineLifecycle &engine,
                                            std::span<const Operation> selected_operations)
{
    const auto has = [&](Operation operation) {
        return std::ranges::find(selected_operations, operation) != selected_operations.end();
    };
    const bool package = has(Operation::Package);
    const bool requires_editor = package || has(Operation::Validate) || has(Operation::Test);
    auto editor = !requires_editor ? Result<bool>::success(true)
                                   : unreal_detail::unreal_nonempty_file(engine.editor_command);
    if (auto *error = editor.error_if())
    {
        return Result<SourceSetupNeeds>::failure(std::move(*error));
    }

    const bool build_editor = !*editor.value_if();
    const bool qualified_recipe = matches_unreal_source_recipe(engine);
    auto shader =
        !requires_editor
            ? Result<bool>::success(true)
            : unreal_detail::unreal_nonempty_file(engine.root / win_binaries / "ShaderCompileWorker.exe");
    if (auto *error = shader.error_if())
    {
        return Result<SourceSetupNeeds>::failure(std::move(*error));
    }

    const bool build_shader_worker = !*shader.value_if();
    const bool build = build_editor || (qualified_recipe && build_shader_worker) || package ||
                       has(Operation::Build) || has(Operation::BuildEditor);
    const bool automation = package || has(Operation::BuildEditor);

    return Result<SourceSetupNeeds>::success(SourceSetupNeeds{
        build, requires_editor, automation, build_editor, build_shader_worker, package, qualified_recipe});
}

Result<bool> owned_setup_script(const fs::path &root, const fs::path &source)
{
    auto available = unreal_detail::unreal_nonempty_file(source);
    if (!available || !*available.value_if())
    {
        return available;
    }

    std::error_code status;
    const auto canonical_root = fs::canonical(root, status);
    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot resolve Unreal source checkout: " + status.message()});
    }

    const auto executable = fs::canonical(source, status);
    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot resolve Unreal setup entry point: " + status.message()});
    }

    return Result<bool>::success(artifacts::contains_path(canonical_root, executable));
}

} // namespace

UnrealSourcePreparation inspect_unreal_source_setup(const UnrealEngineLifecycle &engine, HostTarget host,
                                                    std::span<const Operation> selected_operations)
{
    UnrealSourcePreparation result;
    if (engine.distribution != UnrealBuildDistribution::SourceBuilt || !supports_unreal_source_setup(host))
    {
        return result;
    }

    auto required = source_setup_needs(engine, selected_operations);
    if (auto *error = required.error_if())
    {
        result.blocker = std::move(error->message);
        return result;
    }

    const auto &needs = *required.value_if();
    if (!needs.build && !needs.requires_editor)
    {
        return result;
    }

    const auto &root = engine.root;
    const auto add = [&](std::string name, const fs::path &source, std::vector<std::string> arguments,
                         std::vector<std::string_view> provides = {}) {
        auto available = owned_setup_script(root, source);
        if (!available || !*available.value_if())
        {
            if (result.blocker.empty())
            {
                auto script_name = platform::path_to_utf8(source);
                result.blocker = available
                                     ? "Restore the Unreal source setup entry point " +
                                           (script_name ? *script_name.value_if() : std::string("script"))
                                     : available.error_if()->message;
            }

            return;
        }

        result.actions.push_back({std::move(name), source, std::move(arguments), std::move(provides)});
    };
    if (!engine.metadata_blocker.empty())
    {
        result.blocker = engine.metadata_blocker;
        return result;
    }

    if (needs.build &&
        !inspect_build_prerequisites(engine, needs.qualified_recipe, needs.package, result, add))
    {
        return result;
    }

    auto targets = inspect_target_prerequisites(engine, needs.automation, needs.build_editor,
                                                needs.build_shader_worker, needs.package, add);
    if (auto *error = targets.error_if())
    {
        result.blocker = std::move(error->message);
        return result;
    }

    if (engine.perforce_import && !result.actions.empty())
    {
        result.actions.clear();
        result.blocker = "Prepare the attested Perforce engine in a separately qualified operator workflow";
    }

    return result;
}

} // namespace dh
