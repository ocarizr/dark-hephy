#include "adapter_internals.hpp"
#include <algorithm>
#include <models/legacy/host_target.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/process.hpp>
#include <sstream>

namespace fs = std::filesystem;

namespace dh::unreal_detail
{
Result<int> launch(const fs::path &exe, const std::vector<std::string> &args,
                   const UnrealProcessContext &context, const fs::path &log, unsigned timeout_ms,
                   const fs::path &working_directory, std::string_view windows_command_tail,
                   ProcessOutput output, std::span<std::byte> private_response, bool allow_empty_response,
                   const fs::path &private_input)
{
    auto result = platform::run_process({exe, args, context, log, working_directory,
                                         std::chrono::milliseconds(timeout_ms), windows_command_tail, output,
                                         private_response, allow_empty_response, private_input});
    if (const auto *error = result.error_if();
        error && (error->code == ErrorCode::Unavailable || error->code == ErrorCode::IoFailure))
    {
        return Result<int>::success(1);
    }

    return result;
}

Result<bool> unreal_nonempty_file(const fs::path &path)
{
    if (path.empty())
    {
        return Result<bool>::success(false);
    }

    auto found = unreal_regular_file(path);
    if (!found || !*found.value_if())
    {
        return found;
    }

    std::error_code status;
    const auto bytes = fs::file_size(path, status);
    if (status)
    {
        return Result<bool>::failure(
            {ErrorCode::IoFailure, "Cannot measure Unreal file: " + status.message()});
    }

    return Result<bool>::success(bytes != 0);
}

} // namespace dh::unreal_detail

namespace dh
{
Result<UnrealEngineLifecycle> reinspect_unreal_source(const UnrealEngineLifecycle &engine, HostTarget host)
{
    auto current = inspect_unreal_engine(engine.root, host, engine.inspect_source);
    if (!current.metadata_blocker.empty() || current.distribution != UnrealBuildDistribution::SourceBuilt ||
        current.source_version != engine.source_version ||
        current.source_revision != engine.source_revision || current.changelist != engine.changelist ||
        current.perforce_import != engine.perforce_import)
    {
        return Result<UnrealEngineLifecycle>::failure(
            {ErrorCode::DependencyFailure,
             "The selected Unreal source checkout changed during setup or execution"});
    }

    return Result<UnrealEngineLifecycle>::success(std::move(current));
}

namespace
{
Result<void> source_checkpoint(const UnrealProcessContext &process)
{
    if (process.cancelled && process.cancelled())
    {
        return Result<void>::failure({ErrorCode::Cancelled, "Run cancelled"});
    }

    return Result<void>::success();
}

Result<void> write_setup_receipt(const EngineSetupAction &action, const fs::path &root,
                                 const fs::path &output, int exit_code)
{
    auto source = platform::path_to_utf8(action.source);
    auto cwd = platform::path_to_utf8(root);
    for (auto *name : {&source, &cwd})
    {
        if (auto *error = name->error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    std::ostringstream receipt;
    receipt << "{\"source\":" << artifacts::json_string(*source.value_if())
            << ",\"cwd\":" << artifacts::json_string(*cwd.value_if()) << ",\"arguments\":[";
    std::string_view separator;
    for (const auto &arg : action.arguments)
    {
        receipt << separator << artifacts::json_string(arg);
        separator = ",";
    }

    receipt << "],\"exit_code\":" << exit_code << "}\n";
    return unreal_detail::write_evidence(output / (action.name + ".json"), receipt.str());
}

Result<int> run_source_setup_action(const EngineSetupAction &action, const fs::path &root,
                                    const fs::path &output, const fs::path &log,
                                    const fs::path &command_interpreter, const UnrealProcessContext &context)
{
    auto exe = action.source;
    auto args = action.arguments;
    std::string windows_command_tail;
    if (action.source.extension() == ".bat")
    {
        // cmd.exe requires its own quoting. Every token here comes from the fixed adapter catalog.
        auto script = platform::path_to_utf8(action.source.lexically_relative(root).make_preferred());
        if (auto *error = script.error_if())
        {
            return Result<int>::failure(std::move(*error));
        }

        windows_command_tail = "/d /s /v:off /c \"call " + *script.value_if();
        for (const auto &arg : action.arguments)
        {
            windows_command_tail += ' ' + arg;
        }

        windows_command_tail += '"';
        exe = command_interpreter;
        args.clear();
    }

    auto exited = unreal_detail::launch(exe, args, context, log, 0, root, windows_command_tail);
    if (auto *error = exited.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    auto written = write_setup_receipt(action, root, output, *exited.value_if());
    if (auto *error = written.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    return exited;
}

Result<void> run_source_setup_actions(const fs::path &root, const fs::path &output,
                                      const fs::path &command_interpreter,
                                      const UnrealProcessContext &process,
                                      std::span<const EngineSetupAction> planned,
                                      std::vector<EngineSetupAction> pending, const auto &inspect)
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

        auto proceed = source_checkpoint(process);
        if (!proceed)
        {
            return proceed;
        }

        const auto log = output / (action.name + ".log");
        auto exit_code = run_source_setup_action(action, root, output, log, command_interpreter, context);
        if (auto *error = exit_code.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        auto completed = source_checkpoint(process);
        if (!completed)
        {
            return completed;
        }

        auto name = platform::path_to_utf8(log);
        if (auto *error = name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*exit_code.value_if() != 0)
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure, "Unreal source setup failed for " + action.name + " (exit " +
                                                   std::to_string(*exit_code.value_if()) + "). See " +
                                                   *name.value_if()});
        }

        auto observed = inspect();
        if (auto *error = observed.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        pending = std::move(*observed.value_if());
        if (std::ranges::find(pending, action) != pending.end())
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure,
                 "Unreal source setup did not produce " + action.name + ". See " + *name.value_if()});
        }
    }

    if (!pending.empty())
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure, "Unreal source setup left required tools unavailable"});
    }

    return Result<void>::success();
}

Result<std::vector<EngineSetupAction>> remaining_actions(
    const UnrealEngineLifecycle &engine, HostTarget host, std::span<const Operation> selected_operations,
    const VerifySourcePrerequisites &verify_prerequisites)
{
    auto current = reinspect_unreal_source(engine, host);
    if (auto *error = current.error_if())
    {
        return Result<std::vector<EngineSetupAction>>::failure(std::move(*error));
    }

    auto verified = verify_prerequisites(*current.value_if());
    if (auto *error = verified.error_if())
    {
        return Result<std::vector<EngineSetupAction>>::failure(std::move(*error));
    }

    auto state = inspect_unreal_source_setup(*current.value_if(), host, selected_operations);
    if (!state.blocker.empty())
    {
        return Result<std::vector<EngineSetupAction>>::failure(
            {ErrorCode::DependencyFailure, std::move(state.blocker)});
    }

    return Result<std::vector<EngineSetupAction>>::success(std::move(state.actions));
}

Result<void> prepare_source_actions(const UnrealEngineLifecycle &engine, const fs::path &output,
                                    const UnrealProcessContext &process,
                                    std::span<const EngineSetupAction> planned, const auto &inspect)
{
    auto pending = inspect();
    if (auto *error = pending.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (std::ranges::any_of(*pending.value_if(), [&](const auto &action) {
            return std::ranges::find(planned, action) == planned.end();
        }))
    {
        return Result<void>::failure({ErrorCode::DependencyFailure,
                                      "The required Unreal source setup actions changed during the run"});
    }

    if (pending.value_if()->empty())
    {
        return Result<void>::success();
    }

    std::error_code status;
    if (!fs::create_directory(output, status))
    {
        auto name = platform::path_to_utf8(output);
        return Result<void>::failure(
            {ErrorCode::IoFailure, status
                                       ? "Cannot create source setup evidence directory: " + status.message()
                                       : "Source setup evidence directory already exists: " +
                                             (name ? *name.value_if() : std::string("output"))});
    }

    auto interpreter = platform::system_command_interpreter();
    if (auto *error = interpreter.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return run_source_setup_actions(engine.root, output, *interpreter.value_if(), process, planned,
                                    std::move(*pending.value_if()), inspect);
}
} // namespace

Result<void> prepare_unreal_source(const UnrealEngineLifecycle &engine, HostTarget host,
                                   std::span<const Operation> selected_operations,
                                   std::span<const EngineSetupAction> planned, const fs::path &output,
                                   const UnrealProcessContext &process,
                                   const VerifySourcePrerequisites &verify_prerequisites)
{
    if (current_host_target() != HostTarget::Windows)
    {
        return Result<void>::failure({ErrorCode::InvalidState, "Unreal source setup requires Windows x64"});
    }

    if (!verify_prerequisites)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidState, "Unreal source setup requires prerequisite verification"});
    }

    const auto inspect = [&] {
        return remaining_actions(engine, host, selected_operations, verify_prerequisites);
    };
    const auto prepare = [&] { return prepare_source_actions(engine, output, process, planned, inspect); };
    if (planned.empty())
    {
        return prepare();
    }

    return platform::with_session_lock(
        L"Local\\DarkHephy.Unreal.SourceSetup", [&] { return source_checkpoint(process); }, prepare,
        "Could not open the Unreal source setup lock", "Could not acquire the Unreal source setup lock");
}
} // namespace dh
