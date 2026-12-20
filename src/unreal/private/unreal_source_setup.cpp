#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "darkhephy/unreal/unreal_environment.hpp"
#include "unreal_detail.hpp"
#include <algorithm>
#include <fstream>
#include <stdexcept>
#if defined(_WIN32) && defined(_M_X64)
#include <memory>
#include <windows.h>
#endif

namespace dh
{
namespace fs = std::filesystem;

namespace
{
constexpr auto batch_directory = "Engine/Build/BatchFiles";
constexpr auto win_binaries = "Engine/Binaries/Win64";
constexpr auto git_dependencies = "Engine/Binaries/DotNET/GitDependencies/win-x64/GitDependencies.exe";
constexpr auto win_registration = "Engine/Source/Programs/UnrealBuildTool/Platform/Windows/UEBuildWindows.cs";

bool tool_available(const fs::path &path)
{
    return !path.empty() && fs::is_regular_file(path) && fs::file_size(path) != 0;
}

bool dotnet_sdk_available(const fs::path &host)
{
    const auto sdk = host.parent_path() / "sdk";
    if (!tool_available(host) || !fs::is_directory(sdk))
    {
        return false;
    }

    return std::ranges::any_of(fs::directory_iterator(sdk), [](const auto &version) {
        return tool_available(version.path() / "dotnet.dll");
    });
}

} // namespace

bool unreal_detail::automation_scripts_available(const fs::path &automation)
{
    const auto scripts = automation.parent_path() / "AutomationScripts";
    if (!tool_available(automation) || !fs::is_directory(scripts))
    {
        return false;
    }

    bool core = false;
    bool windows = false;
    for (const auto &item : fs::recursive_directory_iterator(scripts))
    {
        if (tool_available(item.path()))
        {
            const auto module_directory = item.path().parent_path().parent_path().filename();
            core |=
                module_directory == "Scripts" && item.path().filename() == "AutomationScripts.Automation.dll";
            windows |= (module_directory == "Windows" || module_directory == "Win") &&
                       item.path().filename() == "Win.Automation.dll";
        }

        if (core && windows)
        {
            return true;
        }
    }

    return false;
}

bool supports_unreal_source_setup(HostTarget host)
{
#if defined(_WIN32) && defined(_M_X64)
    return host == HostTarget::Windows;
#else
    static_cast<void>(host);
    return false;
#endif
}

namespace
{
bool inspect_build_prerequisites(const UnrealEngineLifecycle &engine, bool qualified_recipe, bool package,
                                 UnrealSourcePreparation &result, const auto &add)
{
    const auto &root = engine.root;
    const auto batch = root / batch_directory;
    if (!fs::is_regular_file(root / win_registration))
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
    if (engine.dotnet_hosts.empty() || !dotnet_sdk_available(engine.dotnet_hosts.front()) ||
        (qualified_recipe && (missing(RequirementKind::tool, unreal_source_dependencies) ||
                              missing(RequirementKind::runtime, unreal_dotnet_runtime) ||
                              (package && missing(RequirementKind::runtime, unreal_dotnet_desktop)))))
    {
        add(unreal_source_dependencies, root / git_dependencies, {},
            {unreal_dotnet, unreal_dotnet_runtime, unreal_dotnet_desktop});
    }

    if (!tool_available(engine.build_tool))
    {
        add("unreal_build_tool", batch / "BuildUBT.bat", {"quiet"});
    }

    return true;
}
} // namespace

namespace
{
void inspect_target_prerequisites(const UnrealEngineLifecycle &engine, bool automation, bool build_editor,
                                  bool build_shader_worker, bool package, const auto &add)
{
    const auto binaries = engine.root / win_binaries;
    const auto batch = engine.root / batch_directory;
    const auto build_target = [&](std::string name, std::string target,
                                  std::string configuration = "Development") {
        add(std::move(name), batch / "Build.bat",
            {std::move(target), "Win64", std::move(configuration), "-WaitMutex"});
    };
    if (automation && !unreal_detail::automation_scripts_available(engine.automation_tool))
    {
        add(unreal_requirements::unreal_automation_tool, batch / "RunUAT.bat", {"-List"},
            {unreal_requirements::unreal_automation_scripts});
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
        if (!tool_available(binaries / "UnrealPak.exe"))
        {
            build_target("unreal_pak", "UnrealPak");
        }

        if (!tool_available(binaries / "BootstrapPackagedGame-Win64-Shipping.exe"))
        {
            build_target("unreal_bootstrap_packaged_game", "BootstrapPackagedGame", "Shipping");
        }
    }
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

SourceSetupNeeds source_setup_needs(const UnrealEngineLifecycle &engine,
                                    std::span<const Operation> selected_operations)
{
    const auto has = [&](Operation operation) {
        return std::ranges::find(selected_operations, operation) != selected_operations.end();
    };
    const bool package = has(Operation::Package);
    const bool requires_editor = package || has(Operation::Validate) || has(Operation::Test);
    const bool build_editor = requires_editor && !tool_available(engine.editor_command);
    const bool qualified_recipe = matches_unreal_source_recipe(engine);
    const bool build_shader_worker =
        requires_editor && !tool_available(engine.root / win_binaries / "ShaderCompileWorker.exe");
    const bool build = build_editor || (qualified_recipe && build_shader_worker) || package ||
                       has(Operation::Build) || has(Operation::BuildEditor);
    const bool automation = package || has(Operation::BuildEditor);

    return {build, requires_editor, automation, build_editor, build_shader_worker, package, qualified_recipe};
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

    const auto needs = source_setup_needs(engine, selected_operations);
    if (!needs.build && !needs.requires_editor)
    {
        return result;
    }

    const auto &root = engine.root;
    const auto add = [&](std::string name, const fs::path &source, std::vector<std::string> arguments,
                         std::vector<std::string_view> provides = {}) {
        if (!tool_available(source) || !artifacts::contains_path(fs::canonical(root), fs::canonical(source)))
        {
            if (result.blocker.empty())
            {
                result.blocker = "Restore the Unreal source setup entry point " + path_utf8(source);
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

    inspect_target_prerequisites(engine, needs.automation, needs.build_editor, needs.build_shader_worker,
                                 needs.package, add);

    if (engine.perforce_import && !result.actions.empty())
    {
        result.actions.clear();
        result.blocker = "Prepare the attested Perforce engine in a separately qualified operator workflow";
    }

    return result;
}

UnrealEngineLifecycle reinspect_unreal_source(const UnrealEngineLifecycle &engine, HostTarget host)
{
    auto current = inspect_unreal_engine(engine.root, host, engine.inspect_source);
    if (!current.metadata_blocker.empty() || current.distribution != UnrealBuildDistribution::SourceBuilt ||
        current.source_version != engine.source_version ||
        current.source_revision != engine.source_revision || current.changelist != engine.changelist ||
        current.perforce_import != engine.perforce_import)
    {
        throw std::runtime_error("The selected Unreal source checkout changed during setup or execution");
    }

    return current;
}

namespace
{
[[maybe_unused]] int run_source_setup_action(const EngineSetupAction &action, const fs::path &root,
                                             const fs::path &output, const fs::path &log,
                                             const fs::path &command_interpreter,
                                             const UnrealProcessContext &context)
{
    auto exe = action.source;
    auto args = action.arguments;
    std::string windows_command_tail;
    if (action.source.extension() == ".bat")
    {
        // cmd.exe requires its own quoting. Every token here comes from the fixed adapter catalog.
        const auto script = action.source.lexically_relative(root).make_preferred();
        windows_command_tail = "/d /s /v:off /c \"call " + path_utf8(script);
        for (const auto &arg : action.arguments)
        {
            windows_command_tail += ' ' + arg;
        }

        windows_command_tail += '"';
        exe = command_interpreter;
        args.clear();
    }

    const auto exit_code = unreal_detail::launch(exe, args, context, log, 0, root, windows_command_tail);
    std::ofstream receipt(output / (action.name + ".json"), std::ios::binary);
    receipt.exceptions(std::ios::badbit | std::ios::failbit);
    receipt << "{\"source\":" << artifacts::json_string(path_utf8(action.source))
            << ",\"cwd\":" << artifacts::json_string(path_utf8(root)) << ",\"arguments\":[";
    std::string_view separator;
    for (const auto &arg : action.arguments)
    {
        receipt << separator << artifacts::json_string(arg);
        separator = ",";
    }

    receipt << "],\"exit_code\":" << exit_code << "}\n";
    receipt.close();

    return exit_code;
}

[[maybe_unused]] void run_source_setup_actions(const fs::path &root, const fs::path &output,
                                               const fs::path &command_interpreter,
                                               const UnrealProcessContext &process,
                                               std::span<const EngineSetupAction> planned,
                                               std::vector<EngineSetupAction> pending, const auto &checkpoint,
                                               const auto &inspect)
{
    auto context = process;
    context.environment.insert_or_assign("UE_USE_SYSTEM_DOTNET", "0");
    context.environment.insert_or_assign("UE_DOTNET_VERSION", "0");
    context.environment.insert_or_assign("ForcePrecompiledUAT", fs::path{});
    for (const auto &action : planned)
    {
        if (std::ranges::find(pending, action) == pending.end())
        {
            continue;
        }

        checkpoint();
        const auto log = output / (action.name + ".log");
        const auto exit_code =
            run_source_setup_action(action, root, output, log, command_interpreter, context);
        checkpoint();
        if (exit_code != 0)
        {
            throw std::runtime_error("Unreal source setup failed for " + action.name + " (exit " +
                                     std::to_string(exit_code) + "). See " + path_utf8(log));
        }

        pending = inspect();
        if (std::ranges::find(pending, action) != pending.end())
        {
            throw std::runtime_error("Unreal source setup did not produce " + action.name + ". See " +
                                     path_utf8(log));
        }
    }

    if (!pending.empty())
    {
        throw std::runtime_error("Unreal source setup left required tools unavailable");
    }
}
} // namespace

void prepare_unreal_source(const UnrealEngineLifecycle &engine, HostTarget host,
                           std::span<const Operation> selected_operations,
                           std::span<const EngineSetupAction> planned, const fs::path &output,
                           const UnrealProcessContext &process,
                           const VerifySourcePrerequisites &verify_prerequisites)
{
#if defined(_WIN32) && defined(_M_X64)
    const auto checkpoint = [&] {
        if (process.cancelled && process.cancelled())
        {
            throw std::runtime_error("Run cancelled");
        }
    };
    const auto inspect = [&] {
        const auto current = reinspect_unreal_source(engine, host);
        verify_prerequisites(current);
        auto state = inspect_unreal_source_setup(current, host, selected_operations);
        if (!state.blocker.empty())
        {
            throw std::runtime_error(state.blocker);
        }

        return state.actions;
    };
    if (planned.empty())
    {
        if (!inspect().empty())
        {
            throw std::runtime_error("The required Unreal source setup actions changed during the run");
        }

        return;
    }

    const std::unique_ptr<void, decltype(&CloseHandle)> mutex(
        CreateMutexW(nullptr, FALSE, L"Local\\DarkHephy.Unreal.SourceSetup"), CloseHandle);
    if (!mutex)
    {
        throw std::runtime_error("Could not open the Unreal source setup lock");
    }

    DWORD wait;
    do
    {
        checkpoint();
        wait = WaitForSingleObject(mutex.get(), 250);
    } while (wait == WAIT_TIMEOUT);

    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED)
    {
        throw std::runtime_error("Could not acquire the Unreal source setup lock");
    }

    // Release ownership before closing the handle, including on a failed command.
    const std::unique_ptr<void, decltype(&ReleaseMutex)> ownership(mutex.get(), ReleaseMutex);
    auto pending = inspect();
    if (std::ranges::any_of(
            pending, [&](const auto &action) { return std::ranges::find(planned, action) == planned.end(); }))
    {
        throw std::runtime_error("The required Unreal source setup actions changed during the run");
    }

    if (pending.empty())
    {
        return;
    }

    if (!fs::create_directory(output))
    {
        throw std::runtime_error("Source setup evidence directory already exists: " + path_utf8(output));
    }

    wchar_t system_directory[MAX_PATH];
    const auto length = GetSystemDirectoryW(system_directory, MAX_PATH);
    if (!length || length >= MAX_PATH)
    {
        throw std::runtime_error("Could not locate the Windows system command interpreter");
    }

    const auto command_interpreter = fs::path(system_directory) / "cmd.exe";
    run_source_setup_actions(engine.root, output, command_interpreter, process, planned, std::move(pending),
                             checkpoint, inspect);
#else
    static_cast<void>(engine);
    static_cast<void>(host);
    static_cast<void>(selected_operations);
    static_cast<void>(planned);
    static_cast<void>(output);
    static_cast<void>(process);
    static_cast<void>(verify_prerequisites);
    throw std::logic_error("Unreal source setup requires Windows x64");
#endif
}
} // namespace dh
