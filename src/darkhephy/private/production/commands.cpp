#include "production/workflow_observations.hpp"
#include "production/workflow_runtime.hpp"
#include <application/publication_planning.hpp>
#include <cstdlib>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/files.hpp>
#include <platform_contracts/publication_paths.hpp>
#include <ugs/config.hpp>
#include <unreal/environment.hpp>
#include <unreal/package_evidence.hpp>

namespace dh::production
{
Result<std::optional<std::string>> public_environment(std::string_view name)
{
    return platform::environment_value(name);
}

namespace
{
using namespace application;

Result<OutputWrite> create_command_file(const fs::path &path, std::string_view bytes)
{
    switch (platform::create_exclusive_file(path, bytes))
    {
    case platform::ExclusiveWrite::Complete:
        return Result<OutputWrite>::success(OutputWrite::Complete);
    case platform::ExclusiveWrite::CannotCreate:
        return Result<OutputWrite>::success(OutputWrite::CannotCreate);
    case platform::ExclusiveWrite::Incomplete:
        return Result<OutputWrite>::success(OutputWrite::Incomplete);
    }

    return Result<OutputWrite>::failure({ErrorCode::InvalidState, "Unknown exclusive file write outcome"});
}

Result<std::string> configure_archive(std::string_view existing, const UgsConfigRequest &request)
{
    using namespace ugs;
    return configure_ugs_archive(existing, request.depot_project, request.editor_archive,
                                 request.modern ? UgsArchiveSyntax::Modern : UgsArchiveSyntax::Legacy);
}

Result<std::string> read_definition(const fs::path &path)
{
    auto display = platform::path_to_utf8(path);
    if (auto *error = display.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return platform::read_file(path, "Cannot open " + *display.value_if());
}

Result<void> validate_engine_inputs(const Definition &file, const fs::path &path)
{
    if (file.engine.provider != unreal_provider)
    {
        return Result<void>::success();
    }

    for (const auto &[name, asset] : file.engine.scenes)
    {
        if (asset.source.token != SourceToken::StringTemplate &&
            asset.source.token != SourceToken::VariableReference)
        {
            continue;
        }

        auto required = require_unreal_game_map(asset.value);
        if (const auto *failure = required.error_if())
        {
            auto display = platform::generic_path_to_utf8(path);
            if (auto *error = display.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            return Result<void>::failure(
                {ErrorCode::InvalidInput,
                 *display.value_if() + ": " + at_source(asset.source, failure->message)});
        }
    }

    return Result<void>::success();
}

Result<std::string> read_ugs_config(const fs::path &path)
{
    return platform::read_file(path, "Cannot open the UGS configuration");
}

Result<bool> is_project_file(const fs::path &path)
{
    return path.extension() == unreal_project_extension ? filesystem_test(path, fs::is_regular_file)
                                                        : Result<bool>::success(false);
}

struct CommandServices
{
    const WorkflowOptions &o;
    OperatorProfile operator_profile{std::getenv(profile_environment)};
    ObservedEngine engine{};
    std::optional<SourceSnapshot> source{};
    std::optional<source_control::GitWorkspace> git_workspace{};
    Destinations destinations{};

    Result<WorkflowPlanning> observe(const Definition &file, WorkflowUse use);
    Result<ProjectReport> inspect_project(const Definition &file);
    Result<Outcome> require_worker() const;
    Result<Outcome> execute(const Definition &file, const ResolvedPlan &plan, ExecutionMode mode);
};

Result<WorkflowPlanning> CommandServices::observe(const Definition &file, WorkflowUse use)
{
    auto planning = observe_unreal_workflow(o, file, use, engine, operator_profile);
    if (const auto *report = planning.value_if())
    {
        source = report->source;
        git_workspace = report->git_workspace;
    }

    return planning;
}

Result<ProjectReport> CommandServices::inspect_project(const Definition &file)
{
    auto selected = unreal_project(o, file.engine);
    if (auto *error = selected.error_if())
    {
        return Result<ProjectReport>::failure(std::move(*error));
    }

    auto &project = *selected.value_if();
    auto regular = is_project_file(project);
    if (auto *error = regular.error_if())
    {
        return Result<ProjectReport>::failure(std::move(*error));
    }

    if (!*regular.value_if())
    {
        auto display = platform::path_to_utf8(project);
        if (auto *error = display.error_if())
        {
            return Result<ProjectReport>::failure(std::move(*error));
        }

        return Result<ProjectReport>::failure(
            {ErrorCode::NotFound, "Missing Unreal project: " + *display.value_if()});
    }

    auto root = require_engine_root(o);
    if (auto *error = root.error_if())
    {
        return Result<ProjectReport>::failure(std::move(*error));
    }

    engine.lifecycle =
        inspect_unreal_engine(*root.value_if(), current_host_target(), o.providers.engine_source);
    auto observed = o.providers.project_source({project, source_control::ProjectInspection::Workspace});
    if (auto *error = observed.error_if())
    {
        return Result<ProjectReport>::failure(std::move(*error));
    }

    auto &project_source = *observed.value_if();
    const auto blocked =
        !engine.lifecycle->metadata_blocker.empty() || !engine.lifecycle->package_blocker.empty();
    return Result<ProjectReport>::success(
        ProjectReport{std::move(project), std::move(project_source.perforce),
                      blocked ? Outcome::Blocked : Outcome::Complete, std::move(project_source.workspace)});
}

Result<Outcome> CommandServices::require_worker() const
{
    if (engine.source())
    {
        auto clear = require_machine_recovery_clear(o);
        if (auto *error = clear.error_if())
        {
            return Result<Outcome>::failure(std::move(*error));
        }

        auto authority = provisioning::has_machine_install_authority();
        if (auto *error = authority.error_if())
        {
            return Result<Outcome>::failure(std::move(*error));
        }

        if (*authority.value_if())
        {
            auto notice = o.report.notice(RunNotice::StandardWorkerRequired);
            if (auto *error = notice.error_if())
            {
                return Result<Outcome>::failure(std::move(*error));
            }

            return Result<Outcome>::success(Outcome::Blocked);
        }
    }

    return Result<Outcome>::success(Outcome::Complete);
}

Result<Outcome> CommandServices::execute(const Definition &file, const ResolvedPlan &plan, ExecutionMode mode)
{
    if (mode == ExecutionMode::IndependentArchive)
    {
        return run_ugs_application(o, plan);
    }

    if (mode == ExecutionMode::ManagedSetup)
    {
        return run_machine_setup(o, file, plan, operator_profile, engine.source());
    }

    auto watching = platform::watch_cancellation();
    if (auto *error = watching.error_if())
    {
        return Result<Outcome>::failure(std::move(*error));
    }

    if (source)
    {
        auto reported = o.report.source(*source);
        if (auto *error = reported.error_if())
        {
            return Result<Outcome>::failure(std::move(*error));
        }
    }

    auto request = o;
    request.git_workspace = git_workspace;
    return run(request, file, plan, destinations, operator_profile, engine.source());
}

WorkflowPorts workflow_ports(CommandServices &services, std::span<const EngineAdapter> engines)
{
    return {.definition = {read_definition, public_environment, validate_engine_inputs},
            .host = current_host_target(),
            .policy = planning::policy,
            .adapters = engines,
            .authorize_publication =
                [&](const Definition &file, const ResolvedPlan *plan, PublicationUse use) {
                    auto destinations = publication_destinations(
                        services.o.file, file, services.operator_profile, plan, use == PublicationUse::Run);
                    if (auto *error = destinations.error_if())
                    {
                        return Result<void>::failure(std::move(*error));
                    }

                    services.destinations = std::move(*destinations.value_if());
                    return Result<void>::success();
                },
            .observe_workflow = [&](const Definition &file,
                                    WorkflowUse use) { return services.observe(file, use); },
            .inspect_project = [&](const Definition &file) { return services.inspect_project(file); }};
}

Result<EngineLifecycleReport> lifecycle_report(const UnrealEngineLifecycle &e)
{
    auto distribution = unreal_distribution_name(e.distribution);
    if (auto *error = distribution.error_if())
    {
        return Result<EngineLifecycleReport>::failure(std::move(*error));
    }

    auto state = unreal_engine_state_name(e.state);
    if (auto *error = state.error_if())
    {
        return Result<EngineLifecycleReport>::failure(std::move(*error));
    }

    const auto import = e.perforce_import
                            ? std::optional{EngineImportReport{e.perforce_import->change,
                                                               e.perforce_import->attestation_sha256}}
                            : std::nullopt;
    return Result<EngineLifecycleReport>::success(EngineLifecycleReport{
        .root = e.root,
        .distribution = std::string(*distribution.value_if()),
        .state = std::string(*state.value_if()),
        .changelist = e.changelist,
        .source_revision = e.source_revision,
        .perforce_import = import,
        .editor_build_id = e.editor_build_id,
        .project_files = e.project_files,
        .editor = e.editor,
        .editor_command = e.editor_command,
        .build_tool = e.build_tool,
        .automation_tool = e.automation_tool,
        .dotnet_hosts = e.dotnet_hosts,
        .metadata_blocker = e.metadata_blocker,
        .source_blocker = e.source_blocker,
        .compile_blocker = e.compile_blocker,
        .launch_blocker = e.launch_blocker,
        .package_blocker = e.package_blocker,
    });
}

Result<WorkflowPresentation> presentation(WorkflowReport report, const CommandServices &services)
{
    PublicationReport publication{services.destinations.directories, {}};
    for (const auto &[store, grant] : services.destinations.http)
    {
        publication.http_stores.insert(store);
    }

    const auto *observed = services.engine.report(!services.o.engine.empty());
    auto authority = report.plan.environment().machine_installs.empty()
                         ? Result<bool>::success(false)
                         : provisioning::has_machine_install_authority();
    if (auto *error = authority.error_if())
    {
        return Result<WorkflowPresentation>::failure(std::move(*error));
    }

    std::optional<EngineLifecycleReport> lifecycle;
    if (observed)
    {
        auto translated = lifecycle_report(*observed);
        if (auto *error = translated.error_if())
        {
            return Result<WorkflowPresentation>::failure(std::move(*error));
        }

        lifecycle = std::move(*translated.value_if());
    }

    return Result<WorkflowPresentation>::success(WorkflowPresentation{
        std::move(report), std::move(publication), std::move(lifecycle), *authority.value_if()});
}

WorkflowOptions selection(const WorkflowCommand &command, Providers providers)
{
    return {.file = command.workflow.definition.file,
            .name = command.workflow.workflow,
            .engine = command.engine,
            .detailed_environment = command.detailed_environment,
            .providers = providers};
}

Result<DoctorPresentation> doctor_command(const WorkflowCommand &command,
                                          std::span<const EngineAdapter> engines, Providers providers)
{
    const auto selected = selection(command, providers);
    CommandServices services{selected};
    auto report = application::doctor(command.workflow, workflow_ports(services, engines));
    if (auto *error = report.error_if())
    {
        return Result<DoctorPresentation>::failure(std::move(*error));
    }

    if (auto *project = std::get_if<ProjectReport>(report.value_if()))
    {
        auto engine = lifecycle_report(*services.engine.lifecycle);
        if (auto *error = engine.error_if())
        {
            return Result<DoctorPresentation>::failure(std::move(*error));
        }

        return Result<DoctorPresentation>::success(
            ProjectPresentation{std::move(*project), std::move(*engine.value_if())});
    }

    auto *workflow = std::get_if<WorkflowReport>(report.value_if());
    if (!workflow)
    {
        return Result<DoctorPresentation>::failure({ErrorCode::InvalidState, "Missing doctor report"});
    }

    auto presented = presentation(std::move(*workflow), services);
    if (auto *error = presented.error_if())
    {
        return Result<DoctorPresentation>::failure(std::move(*error));
    }

    return Result<DoctorPresentation>::success(std::move(*presented.value_if()));
}

Result<Outcome> run_command(const RunCommand &command, std::span<const EngineAdapter> engines,
                            Providers providers)
{
    std::optional<provisioning::MachineInstallResult> recovery;
    const WorkflowOptions selected{.file = command.workflow.definition.file,
                                   .name = command.workflow.workflow,
                                   .engine = command.engine,
                                   .out = command.output,
                                   .managed_setup_only = command.setup_only,
                                   .report = command.report,
                                   .providers = providers,
                                   .recovery = &recovery};
    CommandServices services{selected};
    auto outcome = application::run(command.workflow, command.setup_only, workflow_ports(services, engines),
                                    {[&] { return services.require_worker(); },
                                     [&](const auto &file, const auto &plan, ExecutionMode mode) {
                                         return services.execute(file, plan, mode);
                                     }});
    if (recovery && !outcome)
    {
        auto reported = command.report.machine_recovery(*recovery);
        if (auto *error = reported.error_if())
        {
            return Result<Outcome>::failure(std::move(*error));
        }

        return Result<Outcome>::success(machine_outcome(recovery->outcome));
    }

    return outcome;
}

Result<fs::path> relative_project(const fs::path &path, const fs::path &base)
{
    std::error_code status;
    auto relative = fs::relative(path, base, status);
    if (status)
    {
        return Result<fs::path>::failure(
            {ErrorCode::IoFailure, fs::filesystem_error("relative", path, base, status).what()});
    }

    return Result<fs::path>::success(std::move(relative));
}
} // namespace

application::Commands commands(std::span<const EngineAdapter> engines, Providers providers)
{
    return {
        .init =
            [](const InitRequest &request) {
                return application::init(
                    request, {.exists = [](const auto &path) { return filesystem_test(path, fs::exists); },
                              .discover_project = discover_unreal_project,
                              .is_project = is_project_file,
                              .relative = relative_project,
                              .create = create_command_file});
            },
        .check =
            [engines, providers](const DefinitionRequest &request) {
                const fs::path engine;
                const WorkflowOptions selected{
                    .file = request.file, .name = {}, .engine = engine, .providers = providers};
                CommandServices services{selected};
                return application::check(request, workflow_ports(services, engines));
            },
        .doctor = [engines, providers](
                      const WorkflowCommand &command) { return doctor_command(command, engines, providers); },
        .plan =
            [engines, providers](const WorkflowCommand &command) {
                const auto selected = selection(command, providers);
                CommandServices services{selected};
                auto report = application::plan(command.workflow, workflow_ports(services, engines));
                if (auto *error = report.error_if())
                {
                    return Result<WorkflowPresentation>::failure(std::move(*error));
                }

                return presentation(std::move(*report.value_if()), services);
            },
        .run = [engines,
                providers](const RunCommand &command) { return run_command(command, engines, providers); },
        .ugs_config =
            [](const UgsConfigRequest &request) {
                return application::ugs_config(
                    request, {.read = read_ugs_config,
                              .configure = configure_archive,
                              .is_regular_file =
                                  [](const auto &path) { return filesystem_test(path, fs::is_regular_file); },
                              .create = create_command_file});
            }};
}
} // namespace dh::production
