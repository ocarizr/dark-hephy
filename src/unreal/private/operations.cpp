#include "adapter_internals.hpp"
#include <models/legacy/host_target.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/process.hpp>

namespace fs = std::filesystem;

namespace dh
{
namespace
{
Result<void> validate_package_binding(const engine::LowerRequest &request)
{
    const auto &options = request.bound.package;
    auto spec = build::resolve(build::BuildOperation::Package, {}, request.host);
    if (auto *error = spec.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const ResolvedBuild legacy{std::move(*spec.value_if())};
    const auto &variant = request.bound.build ? *request.bound.build : legacy;
    if (!variant.target && variant.specification != legacy.specification)
    {
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Unreal package variant needs a qualified target"});
    }

    if (options.name)
    {
        auto name = artifacts::validate_logical_name(*options.name);
        if (auto *error = name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    if (options.content_policy)
    {
        auto scenes = require_content_policy_scenes(*options.content_policy, !options.scenes.empty());
        if (auto *error = scenes.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    return unreal_detail::check_package_variant(variant.specification, options);
}

engine::LoweredOperation package_availability(const engine::LowerRequest &request, bool selected, bool strict)
{
    using namespace engine;
    const auto &options = request.bound.package;
    if (selected && request.probe.eligibility(Capability::PackageSceneSelection) == Status::Unsupported)
    {
        const auto message = current_host_target() == HostTarget::Windows
                                 ? "Unreal selected packaging requires a qualified engine and container mode"
                                 : "Unreal selected packaging requires a qualified installation and mode";
        return {Status::Unsupported, {}, {}, {}, EvidenceKind::Package, message};
    }

    const auto container = options.container.value_or(PackageContainer::Pak);
    if (selected && container != PackageContainer::Pak &&
        request.probe.eligibility(Capability::PackageIoStore) != Status::Ready)
    {
        return {request.probe.eligibility(Capability::PackageIoStore),
                {},
                {},
                {},
                EvidenceKind::Package,
                "Unreal selected packaging requires a qualified engine and container mode"};
    }

    if (options.content_policy &&
        request.probe.eligibility(Capability::PackageContentPolicy) != Status::Ready)
    {
        return {request.probe.eligibility(Capability::PackageContentPolicy),
                {},
                {},
                {},
                EvidenceKind::Package,
                "Unreal content policy enforcement requires a qualified UE 5.9.0 installation"};
    }

    if (strict && request.probe.eligibility(Capability::StrictPackage) != Status::Ready)
    {
        return {request.probe.eligibility(Capability::StrictPackage)};
    }

    const auto status = request.probe.eligibility(Capability::Packaging);
    const auto blocker =
        std::ranges::find(request.probe.blockers, Capability::Packaging, &CapabilityBlocker::capability);
    return {status,
            {},
            {},
            {},
            EvidenceKind::Package,
            blocker == request.probe.blockers.end() ? "" : blocker->diagnostic};
}

Result<engine::LoweredOperation> lower_package(const UnrealTools &tools, const engine::LowerRequest &request)
{
    using namespace engine;
    auto valid = validate_package_binding(request);
    if (auto *error = valid.error_if())
    {
        return Result<LoweredOperation>::failure(std::move(*error));
    }

    const auto &options = request.bound.package;
    const bool strict = options.strict.value_or(false);
    const bool selected = !options.scenes.empty() || options.boot || strict;
    const auto available = package_availability(request, selected, strict);
    if (available.status != Status::Ready)
    {
        return Result<LoweredOperation>::success(available);
    }

    LoweredOperation result{Status::Ready,
                            {},
                            {Effect::RunTool, Effect::WriteOutput},
                            {request.output},
                            strict ? EvidenceKind::StrictPackage : EvidenceKind::Package};
    if (selected)
    {
        result.work.emplace_back(Action::PackageSelected);
    }
    else if (request.bound.build && request.bound.build->target)
    {
        result.work.emplace_back(Action::PackageVariant);
    }
    else
    {
        auto project = platform::path_to_utf8(request.project);
        if (auto *error = project.error_if())
        {
            return Result<LoweredOperation>::failure(std::move(*error));
        }

        auto output = platform::path_to_utf8(request.output);
        if (auto *error = output.error_if())
        {
            return Result<LoweredOperation>::failure(std::move(*error));
        }

        auto automation = platform::path_to_utf8(tools.automation);
        if (auto *error = automation.error_if())
        {
            return Result<LoweredOperation>::failure(std::move(*error));
        }

        auto arguments = package_arguments(*project.value_if(), *output.value_if(), request.host);
        if (auto *error = arguments.error_if())
        {
            return Result<LoweredOperation>::failure(std::move(*error));
        }

        auto &args = *arguments.value_if();
        args.insert(args.begin(), std::move(*automation.value_if()));
        result.work.emplace_back(Invocation{tools.dotnet, std::move(args)});
    }

    if (!selected)
    {
        result.effects.push_back(Effect::WriteBuildState);
        result.writable.insert(result.writable.end(), {request.project.parent_path(), tools.root});
    }

    return Result<LoweredOperation>::success(std::move(result));
}

Result<engine::LoweredOperation> lower_editor(const UnrealTools &tools, const engine::LowerRequest &request)
{
    using namespace engine;
    const bool smoke = request.bound.operation == Operation::Test;
    const auto status =
        request.probe.eligibility(smoke ? Capability::AutomationTests : Capability::AssetValidation);
    if (status != Status::Ready)
    {
        return Result<LoweredOperation>::success(LoweredOperation{status});
    }

    auto command = unreal_detail::editor_command(tools, request, smoke);
    if (auto *error = command.error_if())
    {
        return Result<LoweredOperation>::failure(std::move(*error));
    }

    return Result<LoweredOperation>::success(
        LoweredOperation{Status::Ready,
                         {std::move(*command.value_if())},
                         {Effect::RunTool, Effect::WriteOutput},
                         {request.output, request.project.parent_path(), tools.root},
                         smoke ? EvidenceKind::Smoke : EvidenceKind::ToolCompletion});
}

} // namespace

Result<engine::LoweredOperation> UnrealOperationPorts::lower(const engine::LowerRequest &request) const
{
    using namespace engine;
    switch (request.bound.operation)
    {
    case Operation::Package:
        return lower_package(tools, request);
    case Operation::Validate:
    case Operation::Test:
        return lower_editor(tools, request);
    case Operation::Build:
    case Operation::BuildEditor: {
        const bool editor = request.bound.operation == Operation::BuildEditor;
        const auto status =
            request.probe.eligibility(editor ? Capability::EditorBuild : Capability::Compilation);
        if (status != Status::Ready)
        {
            return Result<LoweredOperation>::success(LoweredOperation{status});
        }

        const auto expected = request.bound.build && request.bound.build->target
                                  ? EvidenceKind::Build
                                  : EvidenceKind::ToolCompletion;
        return Result<LoweredOperation>::success(
            LoweredOperation{Status::Ready,
                             {Action::Compile},
                             {Effect::RunTool, Effect::WriteOutput, Effect::WriteBuildState},
                             {request.output, request.project.parent_path(), tools.root},
                             expected});
    }
    default:
        return Result<LoweredOperation>::success(LoweredOperation{
            Status::Unsupported, {}, {}, {}, EvidenceKind::ToolCompletion, "Unknown Unreal operation"});
    }
}

engine::Collection UnrealOperationPorts::collect(engine::EvidenceKind expected,
                                                 const engine::CompletedOperation &completed) const
{
    return engine::collect_evidence(expected, completed);
}

Result<engine::CompletedOperation> UnrealOperationPorts::run(
    const engine::LowerRequest &request, const engine::Work &work,
    std::optional<artifacts::VerifiedProduct> *verified, const UnrealProcessContext &process) const
{
    using namespace engine;
    const auto &step = request.bound;
    const auto &project = request.project;
    const auto &output = request.output;
    if (const auto *invocation = std::get_if<Invocation>(&work))
    {
        if (step.operation == Operation::Test)
        {
            std::error_code ec;
            fs::create_directory(output, ec);
            if (ec)
            {
                return Result<CompletedOperation>::failure(
                    {ErrorCode::IoFailure,
                     "Could not create the Unreal Smoke output directory: " + ec.message()});
            }
        }

        auto launched = platform::run_process({invocation->executable, invocation->arguments, process});
        const auto *error = launched.error_if();
        if (error && error->code != ErrorCode::Unavailable && error->code != ErrorCode::IoFailure)
        {
            return Result<CompletedOperation>::failure(*error);
        }

        const int status = launched ? *launched.value_if() : 1;
        switch (step.operation)
        {
        case Operation::Test:
            return Result<CompletedOperation>::success(unreal_detail::read_smoke_evidence(status, output));
        case Operation::Package:
            return unreal_detail::legacy_package_result(status, request);
        default:
            return Result<CompletedOperation>::success(CompletedOperation{status});
        }
    }

    const auto *action = std::get_if<Action>(&work);
    if (!action)
    {
        return Result<CompletedOperation>::failure(
            {ErrorCode::InvalidState, "Unreal work action is missing"});
    }

    if (*action == Action::Compile)
    {
        return unreal_detail::compile(tools, step, request.host, project, output, process);
    }

    auto spec = build::resolve(build::BuildOperation::Package, {}, request.host);
    if (auto *error = spec.error_if())
    {
        return Result<CompletedOperation>::failure(std::move(*error));
    }

    const ResolvedBuild legacy{std::move(*spec.value_if())};
    const auto &variant = step.build ? *step.build : legacy;
    if (*action == Action::PackageVariant)
    {
        return unreal_detail::run_package_variant(tools, variant, step.package, request.host, project, output,
                                                  process);
    }

    return unreal_detail::package_selected(tools, request.host, variant, step.package, project, output,
                                           verified, process);
}
} // namespace dh
