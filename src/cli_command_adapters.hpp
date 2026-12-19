#pragma once

namespace dh::cli
{
using application::PublicationUse;

constexpr EngineAdapter adapters[]{unreal_adapter};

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
                    throw std::invalid_argument(path_utf8(path) + ": " +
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

void configure_ugs(const Options &o)
{
    const auto result = application::ugs_config(
        {o.config, o.out, o.depot_project, o.editor_archive, o.modern},
        {.read = read_ugs_config,
         .configure = configure_archive,
         .is_regular_file = [](const auto &path) { return fs::is_regular_file(path); },
         .create = create_command_file});
    if (result)
    {
        render_ugs_config(*result);
    }
}

void initialize(const Options &o)
{
    const auto path = application::init(
        {o.file, o.project},
        {.exists = [](const auto &path) { return fs::exists(path); },
         .discover_project = discover_init_project,
         .is_project =
             [](const auto &path) {
                 return path.extension() == unreal_project_extension && fs::is_regular_file(path);
             },
         .relative = [](const auto &path, const auto &base) { return fs::relative(path, base); },
         .create = create_command_file});
    std::cout << path << '\n';
}

void print_check(const application::CheckReport &report)
{
    std::cout << "Definition valid\n";
    for (const auto &item : report.content_policies)
    {
        std::cout << item.workflow << " package step " << item.step << ": ";
        if (item.policy)
        {
            print_content_policy(*item.policy, item.has_scenes, false);
        }
        else
        {
            std::cout << "content_policy requires a runtime input";
        }

        std::cout << '\n';
    }
}

Outcome execution_outcome(int status)
{
    switch (status)
    {
    case 0:
        return Outcome::Complete;
    case unsatisfied_dependencies:
        return Outcome::Blocked;
    case restart_required_exit:
        return Outcome::RestartRequired;
    default:
        return Outcome::Failed;
    }
}

int exit_code(Outcome outcome)
{
    switch (outcome)
    {
    case Outcome::Complete:
        return 0;
    case Outcome::Blocked:
        return unsatisfied_dependencies;
    case Outcome::RestartRequired:
        return restart_required_exit;
    case Outcome::Failed:
        return 1;
    }

    throw std::logic_error("Unknown application outcome");
}

int render_doctor(const application::DoctorReport &report, const CommandServices &services)
{
    if (const auto *project = std::get_if<application::ProjectReport>(&report))
    {
        std::cout << "Project " << project->project << '\n';
        print_engine_lifecycle(*services.engine.lifecycle, false);
        if (project->source)
        {
            print_project_source(*project->source, false);
        }

        return exit_code(project->outcome);
    }

    const auto &workflow = std::get<application::WorkflowReport>(report);
    doctor_workflow(workflow.plan, services.destinations, services.o.json,
                    services.engine.report(!services.o.engine.empty()),
                    workflow.source ? &*workflow.source : nullptr);
    return exit_code(workflow.outcome);
}

int dispatch(const Options &o)
{
    if (o.command == Command::Init)
    {
        initialize(o);
        return 0;
    }

    if (o.command == Command::UgsConfig)
    {
        configure_ugs(o);
        return 0;
    }

    CommandServices services{o};
    const application::WorkflowPorts ports{
        .definition = {read_definition, public_environment, validate_engine_inputs},
        .host = current_host_target(),
        .policy = planning::policy,
        .adapters = adapters,
        .authorize_publication =
            [&](const Definition &file, const ResolvedPlan *plan, PublicationUse use) {
                services.destinations = publication_destinations(o.file, file, services.operator_profile,
                                                                 plan, use == PublicationUse::Run);
            },
        .observe_workflow = [&](const Definition &file,
                                WorkflowUse use) { return services.observe(file, use); },
        .inspect_project = [&](const Definition &file) { return services.inspect_project(file); }};
    const application::WorkflowRequest request{{o.file, o.inputs.explicit_values}, o.name};
    switch (o.command)
    {
    case Command::Check:
        print_check(application::check(request.definition, ports));
        return 0;
    case Command::Doctor:
        return render_doctor(application::doctor(request, ports), services);
    case Command::Plan: {
        const auto report = application::plan(request, ports);
        print_plan(report.plan, services.destinations, o.json,
                   services.engine.report(!services.o.engine.empty()),
                   report.source ? &*report.source : nullptr);
        return exit_code(report.outcome);
    }
    case Command::Run:
        return exit_code(application::run(request, o.managed_setup_only, ports,
                                          {[&] { return services.require_worker(); },
                                           [&](const auto &file, const auto &plan, ExecutionMode mode) {
                                               return services.execute(file, plan, mode);
                                           }}));
    default:
        throw std::invalid_argument("Unknown command. Run " + std::string(executable_name) + " " +
                                    std::string(help_command.spelling));
    }
}
} // namespace dh::cli
