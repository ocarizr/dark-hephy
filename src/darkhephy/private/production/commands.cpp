#include "darkhephy/application/publication_planning.hpp"
#include "darkhephy/perforce/perforce_source.hpp"
#include "darkhephy/unreal/unreal_environment.hpp"
#include "workflow_observations.hpp"
#include "workflow_runtime.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <darkhephy/models/path_text.hpp>
#include <darkhephy/platform_contracts/effects.hpp>
#include <darkhephy/platform_contracts/files.hpp>
#include <fstream>
#include <sstream>

namespace dh::production
{
std::optional<std::string> public_environment(std::string_view name)
{
    return platform::environment_value(name);
}

using application::ExecutionMode;
using application::Outcome;
using application::WorkflowUse;

application::OutputWrite create_command_file(const fs::path &path, std::string_view bytes)
{
    switch (platform::create_exclusive_file(path, bytes))
    {
    case platform::ExclusiveWrite::Complete:
        return application::OutputWrite::Complete;
    case platform::ExclusiveWrite::CannotCreate:
        return application::OutputWrite::CannotCreate;
    case platform::ExclusiveWrite::Incomplete:
        return application::OutputWrite::Incomplete;
    }

    throw std::logic_error("Unknown exclusive file write outcome");
}

std::string configure_archive(std::string_view existing, const application::UgsConfigRequest &request)
{
    using namespace source_control;
    return configure_ugs_archive(existing, request.depot_project, request.editor_archive,
                                 request.modern ? UgsArchiveSyntax::Modern : UgsArchiveSyntax::Legacy);
}

std::string read_definition(const fs::path &path)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream)
    {
        throw std::runtime_error("Cannot open " + path.string());
    }

    std::ostringstream source;
    source << stream.rdbuf();
    return source.str();
}

void validate_engine_inputs(const Definition &file, const fs::path &path)
{
    if (file.engine.provider == unreal_provider)
    {
        for (const auto &[name, asset] : file.engine.scenes)
        {
            if (asset.source.token == SourceToken::StringTemplate ||
                asset.source.token == SourceToken::VariableReference)
            {
                try
                {
                    require_unreal_game_map(asset.value);
                }
                catch (const std::runtime_error &error)
                {
                    throw std::invalid_argument(generic_path_utf8(path) + ": " +
                                                at_source(asset.source, error.what()));
                }
            }
        }
    }
}

fs::path discover_init_project(const fs::path &base)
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

std::string read_ugs_config(const fs::path &path)
{
    return platform::read_file(path, "Cannot open the UGS configuration");
}

struct CommandServices
{
    const WorkflowOptions &o;
    OperatorProfile operator_profile{std::getenv(profile_environment)};
    ObservedEngine engine{};
    std::optional<SourceSnapshot> source{};
    std::optional<source_control::GitWorkspace> git_workspace{};
    Destinations destinations{};

    application::WorkflowPlanning observe(const Definition &file, WorkflowUse use);
    application::ProjectReport inspect_project(const Definition &file);
    Outcome require_worker() const;
    Outcome execute(const Definition &file, const ResolvedPlan &plan, ExecutionMode mode);
};

application::WorkflowPlanning CommandServices::observe(const Definition &file, WorkflowUse use)
{
    auto planning = observe_unreal_workflow(o, file, use, engine, operator_profile);
    source = planning.source;
    git_workspace = planning.git_workspace;
    return planning;
}

application::ProjectReport CommandServices::inspect_project(const Definition &file)
{
    const auto project = unreal_project(o, file.engine);
    if (project.extension() != unreal_project_extension || !fs::is_regular_file(project))
    {
        throw std::runtime_error("Missing Unreal project: " + project.string());
    }

    engine.lifecycle =
        inspect_unreal_engine(require_engine_root(o), current_host_target(), o.providers.engine_source);
    const auto project_source =
        o.providers.project_source({project, source_control::ProjectInspection::Workspace});
    const auto blocked =
        !engine.lifecycle->metadata_blocker.empty() || !engine.lifecycle->package_blocker.empty();
    return {project, project_source.perforce, blocked ? Outcome::Blocked : Outcome::Complete,
            project_source.workspace};
}

Outcome CommandServices::require_worker() const
{
    if (engine.source())
    {
        require_machine_recovery_clear();
        if (provisioning::has_machine_install_authority())
        {
            o.report.notice(application::RunNotice::StandardWorkerRequired);
            return Outcome::Blocked;
        }
    }

    return Outcome::Complete;
}

Outcome CommandServices::execute(const Definition &file, const ResolvedPlan &plan, ExecutionMode mode)
{
    if (mode == ExecutionMode::IndependentArchive)
    {
        return run_ugs_application(o, plan);
    }

    if (mode == ExecutionMode::ManagedSetup)
    {
        return run_machine_setup(o, file, plan, operator_profile, engine.source());
    }

    platform::watch_cancellation();
    if (source)
    {
        o.report.source(*source);
    }

    auto request = o;
    request.git_workspace = git_workspace;
    return run(request, file, plan, destinations, operator_profile, engine.source());
}

namespace
{
using namespace application;

WorkflowPorts workflow_ports(CommandServices &services, std::span<const EngineAdapter> engines)
{
    return {.definition = {read_definition, public_environment, validate_engine_inputs},
            .host = current_host_target(),
            .policy = planning::policy,
            .adapters = engines,
            .authorize_publication =
                [&](const Definition &file, const ResolvedPlan *plan, PublicationUse use) {
                    services.destinations = publication_destinations(
                        services.o.file, file, services.operator_profile, plan, use == PublicationUse::Run);
                },
            .observe_workflow = [&](const Definition &file,
                                    WorkflowUse use) { return services.observe(file, use); },
            .inspect_project = [&](const Definition &file) { return services.inspect_project(file); }};
}

EngineLifecycleReport lifecycle_report(const UnrealEngineLifecycle &e)
{
    const auto import = e.perforce_import
                            ? std::optional{EngineImportReport{e.perforce_import->change,
                                                               e.perforce_import->attestation_sha256}}
                            : std::nullopt;
    return {e.root,
            std::string(unreal_distribution_name(e.distribution)),
            std::string(unreal_engine_state_name(e.state)),
            e.changelist,
            e.source_revision,
            import,
            e.editor_build_id,
            e.project_files,
            e.editor,
            e.editor_command,
            e.build_tool,
            e.automation_tool,
            e.dotnet_hosts,
            e.metadata_blocker,
            e.source_blocker,
            e.compile_blocker,
            e.launch_blocker,
            e.package_blocker};
}

WorkflowPresentation presentation(WorkflowReport report, const CommandServices &services)
{
    PublicationReport publication{services.destinations.directories, {}};
    for (const auto &[store, grant] : services.destinations.http)
    {
        publication.http_stores.insert(store);
    }

    const auto *observed = services.engine.report(!services.o.engine.empty());
    const bool authority =
        !report.plan.environment().machine_installs.empty() && provisioning::has_machine_install_authority();
    return {std::move(report), std::move(publication),
            observed ? std::optional{lifecycle_report(*observed)} : std::nullopt, authority};
}

WorkflowOptions selection(const WorkflowCommand &command, Providers providers)
{
    return {.file = command.workflow.definition.file,
            .name = command.workflow.workflow,
            .engine = command.engine,
            .detailed_environment = command.detailed_environment,
            .providers = providers};
}
} // namespace

application::Commands commands(std::span<const EngineAdapter> engines, Providers providers)
{
    return {
        .init =
            [](const InitRequest &request) {
                return application::init(
                    request,
                    {.exists = [](const auto &path) { return fs::exists(path); },
                     .discover_project = discover_init_project,
                     .is_project =
                         [](const auto &path) {
                             return path.extension() == unreal_project_extension && fs::is_regular_file(path);
                         },
                     .relative = [](const auto &path, const auto &base) { return fs::relative(path, base); },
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
        .doctor = [engines, providers](const WorkflowCommand &command) -> DoctorPresentation {
            const auto selected = selection(command, providers);
            CommandServices services{selected};
            auto report = application::doctor(command.workflow, workflow_ports(services, engines));
            if (auto *project = std::get_if<ProjectReport>(&report))
            {
                return ProjectPresentation{std::move(*project), lifecycle_report(*services.engine.lifecycle)};
            }

            return presentation(std::get<WorkflowReport>(std::move(report)), services);
        },
        .plan =
            [engines, providers](const WorkflowCommand &command) {
                const auto selected = selection(command, providers);
                CommandServices services{selected};
                return presentation(application::plan(command.workflow, workflow_ports(services, engines)),
                                    services);
            },
        .run =
            [engines, providers](const RunCommand &command) {
                const WorkflowOptions selected{.file = command.workflow.definition.file,
                                               .name = command.workflow.workflow,
                                               .engine = command.engine,
                                               .out = command.output,
                                               .managed_setup_only = command.setup_only,
                                               .report = command.report,
                                               .providers = providers};
                CommandServices services{selected};
                return application::run(command.workflow, command.setup_only,
                                        workflow_ports(services, engines),
                                        {[&] { return services.require_worker(); },
                                         [&](const auto &file, const auto &plan, ExecutionMode mode) {
                                             return services.execute(file, plan, mode);
                                         }});
            },
        .ugs_config =
            [](const UgsConfigRequest &request) {
                return application::ugs_config(
                    request, {.read = read_ugs_config,
                              .configure = configure_archive,
                              .is_regular_file = [](const auto &path) { return fs::is_regular_file(path); },
                              .create = create_command_file});
            }};
}
} // namespace dh::production
