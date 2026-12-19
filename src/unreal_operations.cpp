#include "host_target.hpp"
#include "unreal_detail.hpp"
#include <charconv>
#include <fstream>

namespace fs = std::filesystem;

namespace dh
{
using unreal_detail::launch;
using unreal_detail::utf8;

UnrealOperationPorts::UnrealOperationPorts(UnrealTools selected_tools) : tools(std::move(selected_tools))
{
}

EngineAdapter UnrealOperationPorts::describe() const
{
    return unreal_adapter;
}

engine::ProbeResult UnrealOperationPorts::probe(const engine::ProbeRequest &request) const
{
    engine::ProbeResult result;
    result.adapter =
        request.inspect_package_variants ? unreal_package_adapter(request.root, request.host) : describe();
    if (request.root.empty())
    {
        return result;
    }

    const auto installed = inspect_unreal_engine(request.root, request.host);
    result.identity = {installed.root, installed.version, installed.editor_build_id,
                       installed.source_revision};
    if (!request.project.empty())
    {
        const auto discovery = discover_unreal_targets(request.root, request.project, request.host);
        for (const auto &variant : discovery.capabilities)
        {
            using enum UnrealTargetEligibility;
            const auto status = variant.eligibility == Eligible      ? engine::Status::Ready
                                : variant.eligibility == Unsupported ? engine::Status::Unsupported
                                                                     : engine::Status::Blocked;
            result.variants.push_back({variant.specification,
                                       variant.target ? std::optional{variant.target->name} : std::nullopt,
                                       status, variant.diagnostic});
        }
    }

    const auto observe = [&](Capability capability, const std::string &diagnostic) {
        using enum environment::ObservationState;
        result.requirements.push_back({capability, {diagnostic.empty() ? present : missing, {}, diagnostic}});
        if (!diagnostic.empty())
        {
            result.blockers.push_back({capability, diagnostic});
        }
    };
    if (installed.distribution == UnrealBuildDistribution::SourceBuilt)
    {
        observe(Capability::EditorBuild, installed.compile_blocker);
        observe(Capability::Compilation, installed.compile_blocker);
        observe(Capability::AssetValidation, installed.launch_blocker);
        observe(Capability::AutomationTests, installed.launch_blocker);
        observe(Capability::Packaging, installed.package_blocker);
    }

    return result;
}

namespace
{
void validate_package_binding(const engine::LowerRequest &request)
{
    const auto &options = request.bound.package;
    const ResolvedBuild legacy{build::resolve(build::BuildOperation::Package, {}, request.host)};
    const auto &variant = request.bound.build ? *request.bound.build : legacy;
    if (!variant.target && variant.specification != legacy.specification)
    {
        throw std::invalid_argument("Unreal package variant needs a qualified target");
    }

    if (options.name)
    {
        artifacts::validate_logical_name(*options.name);
    }

    if (options.content_policy)
    {
        require_content_policy_scenes(*options.content_policy, !options.scenes.empty());
    }

    unreal_detail::check_package_variant(variant.specification, options);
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

engine::LoweredOperation lower_package(const UnrealTools &tools, const engine::LowerRequest &request)
{
    using namespace engine;
    validate_package_binding(request);
    const auto &options = request.bound.package;
    const bool strict = options.strict.value_or(false);
    const bool selected = !options.scenes.empty() || options.boot || strict;
    const auto available = package_availability(request, selected, strict);
    if (available.status != Status::Ready)
    {
        return available;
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
        auto arguments = package_arguments(utf8(request.project), utf8(request.output), request.host);
        arguments.insert(arguments.begin(), utf8(tools.automation));
        result.work.emplace_back(Invocation{tools.dotnet, std::move(arguments)});
    }

    if (!selected)
    {
        result.effects.push_back(Effect::WriteBuildState);
        result.writable.insert(result.writable.end(), {request.project.parent_path(), tools.root});
    }

    return result;
}

engine::LoweredOperation lower_editor(const UnrealTools &tools, const engine::LowerRequest &request)
{
    using namespace engine;
    const bool smoke = request.bound.operation == Operation::Test;
    const auto status =
        request.probe.eligibility(smoke ? Capability::AutomationTests : Capability::AssetValidation);
    if (status != Status::Ready)
    {
        return {status};
    }

    auto args = std::vector<std::string>{utf8(request.project)};
    if (smoke)
    {
        args.insert(args.end(), {"-ExecCmds=Automation RunFilter Smoke; Quit",
                                 "-ReportExportPath=" + utf8(request.output),
                                 "-abslog=" + utf8(request.output / "automation.log"), "-unattended", "-nop4",
                                 "-NullRHI", "-nosplash"});
    }
    else
    {
        args.insert(args.end(), {"-run=DataValidation", "-unattended", "-nop4", "-NullRHI", "-stdout"});
    }

    return {Status::Ready,
            {Invocation{tools.editor, std::move(args)}},
            {Effect::RunTool, Effect::WriteOutput},
            {request.output, request.project.parent_path(), tools.root},
            smoke ? EvidenceKind::Smoke : EvidenceKind::ToolCompletion};
}

engine::CompletedOperation read_smoke_evidence(int exit_code, const fs::path &output)
{
    const auto report = output / "index.json";
    const auto log = output / "automation.log";
    if (exit_code != 0 || !fs::is_regular_file(report))
    {
        return {exit_code};
    }

    std::ifstream evidence(log);
    constexpr std::string_view marker = "LogAutomationCommandLine: Display: Running ";
    std::string line;
    while (std::getline(evidence, line))
    {
        auto start = line.find(marker);
        if (start != std::string::npos)
        {
            unsigned count = 0;
            auto result =
                std::from_chars(line.data() + start + marker.size(), line.data() + line.size(), count);
            if (result.ec == std::errc{} && count > 0 &&
                std::string_view(result.ptr).starts_with(" Automation Tests"))
            {
                return {exit_code, engine::SmokeEvidence{report, log, count}};
            }
        }
    }

    return {exit_code};
}

} // namespace

engine::LoweredOperation UnrealOperationPorts::lower(const engine::LowerRequest &request) const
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
            return {status};
        }

        const auto expected = request.bound.build && request.bound.build->target
                                  ? EvidenceKind::Build
                                  : EvidenceKind::ToolCompletion;
        return {Status::Ready,
                {Action::Compile},
                {Effect::RunTool, Effect::WriteOutput, Effect::WriteBuildState},
                {request.output, request.project.parent_path(), tools.root},
                expected};
    }
    default:
        return {Status::Unsupported, {}, {}, {}, EvidenceKind::ToolCompletion, "Unknown Unreal operation"};
    }
}

engine::Collection UnrealOperationPorts::collect(engine::EvidenceKind expected,
                                                 const engine::CompletedOperation &completed) const
{
    return engine::collect_evidence(expected, completed);
}

namespace
{
engine::CompletedOperation run_lowered(const UnrealTools &tools, const engine::LowerRequest &request,
                                       const engine::Work &work,
                                       std::optional<artifacts::VerifiedProduct> *verified,
                                       const UnrealProcessContext &process)
{
    using namespace engine;
    const auto &step = request.bound;
    const auto &project = request.project;
    const auto &output = request.output;
    if (const auto *invocation = std::get_if<Invocation>(&work))
    {
        if (step.operation == Operation::Test)
        {
            fs::create_directory(output);
        }

        const auto status = launch(invocation->executable, invocation->arguments, process);
        switch (step.operation)
        {
        case Operation::Test:
            return read_smoke_evidence(status, output);
        case Operation::Package:
            return unreal_detail::legacy_package_result(status, request);
        default:
            return {status};
        }
    }

    if (std::get<Action>(work) == Action::Compile)
    {
        return unreal_detail::compile(tools, step, request.host, project, output, process);
    }

    const ResolvedBuild legacy{build::resolve(build::BuildOperation::Package, {}, request.host)};
    const auto &variant = step.build ? *step.build : legacy;
    if (std::get<Action>(work) == Action::PackageVariant)
    {
        return unreal_detail::run_package_variant(tools, variant, step.package, request.host, project, output,
                                                  process);
    }

    return unreal_detail::package_selected(tools.root, request.host, variant, step.package, project, output,
                                           verified, process);
}
} // namespace

int execute(const UnrealTools &tools, const engine::BoundOperation &step, HostTarget target,
            const fs::path &project, const fs::path &output,
            std::optional<artifacts::VerifiedProduct> *verified, const UnrealProcessContext &process)
{
    if (verified)
    {
        verified->reset();
    }

    const UnrealOperationPorts ports(tools);
    const bool selected =
        !step.package.scenes.empty() || step.package.boot || step.package.strict.value_or(false);
    const auto observed = ports.probe({tools.root, target, selected});
    const engine::LowerRequest request{observed, step, target, project, output};
    const auto lowered = ports.lower(request);
    if (lowered.status != engine::Status::Ready)
    {
        throw std::invalid_argument(lowered.diagnostic.empty() ? "Unreal operation is unavailable"
                                                               : lowered.diagnostic);
    }

    const auto completed = run_lowered(tools, request, lowered.work.front(), verified, process);
    const auto result = ports.collect(lowered.expected, completed);
    if (result.status == engine::Status::Ready)
    {
        return 0;
    }

    if (lowered.expected == engine::EvidenceKind::Build &&
        result.status == engine::Status::EvidenceUnavailable)
    {
        throw std::runtime_error(result.diagnostic);
    }

    return step.operation == Operation::Build || step.operation == Operation::BuildEditor ||
                   step.operation == Operation::Validate
               ? completed.exit_code
               : 1;
}
} // namespace dh
