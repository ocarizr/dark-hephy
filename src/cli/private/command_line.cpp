#include "darkhephy/cli/command_line.hpp"
#include "darkhephy/models/version.hpp"
#include "render.hpp"
#include <algorithm>
#include <array>
#include <ostream>
#include <set>

namespace dh::cli
{
namespace
{
using namespace application;
enum class Command
{
    Unknown,
    Init,
    Check,
    Doctor,
    Plan,
    Run,
    UgsConfig,
    Help,
    Version,
};

enum class Option
{
    None,
    File,
    Project,
    Engine,
    Out,
    Json,
    Input,
    ManagedSetupOnly,
    Config,
    DepotProject,
    EditorArchive,
    Modern,
};

constexpr auto executable_name = "darkhephy";
constexpr auto default_definition = "Build.dh";

struct Options
{
    Command command = Command::Unknown;
    std::string name;
    fs::path file = default_definition, project, engine, out;
    fs::path config;
    std::string depot_project, editor_archive;
    bool modern = false;
    bool json = false;
    bool managed_setup_only = false;
    application::DefinitionRequest definition;
};

struct OptionSpec
{
    Option option;
    std::string_view spelling;
    std::string_view value_name;
    fs::path Options::*destination;
    bool Options::*flag = nullptr;
    std::string Options::*text = nullptr;
};

constexpr OptionSpec file_option{Option::File, "--file", "PATH", &Options::file};
constexpr OptionSpec project_option{Option::Project, "--project", "PATH", &Options::project};
constexpr OptionSpec engine_option{Option::Engine, "--engine", "UE_ROOT", &Options::engine};
constexpr OptionSpec out_option{Option::Out, "--out", "NEW_DIR", &Options::out};
constexpr OptionSpec json_option{Option::Json, "--json", {}, nullptr, &Options::json};
constexpr OptionSpec input_option{Option::Input, "--input", "NAME=VALUE", nullptr};
constexpr OptionSpec managed_setup_option{
    Option::ManagedSetupOnly, "--managed-setup-only", {}, nullptr, &Options::managed_setup_only};
constexpr OptionSpec config_option{Option::Config, "--config", "INI", &Options::config};
constexpr OptionSpec depot_project_option{
    Option::DepotProject, "--depot-project", "DEPOT_UPROJECT", nullptr, nullptr, &Options::depot_project};
constexpr OptionSpec editor_archive_option{
    Option::EditorArchive, "--editor-archive", "DEPOT_ZIP", nullptr, nullptr, &Options::editor_archive};
constexpr OptionSpec modern_option{Option::Modern, "--modern", {}, nullptr, &Options::modern};
constexpr OptionSpec option_specs[]{
    file_option,          project_option,        engine_option,        out_option,
    json_option,          input_option,          managed_setup_option, config_option,
    depot_project_option, editor_archive_option, modern_option};

enum class WorkflowArgument
{
    None,
    Optional,
    Required,
};

struct CommandSpec
{
    Command command;
    std::string_view spelling;
    WorkflowArgument workflow;
    // All work commands accept --file. These are the command-specific additions.
    std::array<Option, 5> extra_options;
};

constexpr CommandSpec help_command{Command::Help, "--help", WorkflowArgument::None, {}};
constexpr CommandSpec command_specs[]{
    {Command::Init, "init", WorkflowArgument::None, {Option::Project}},
    {Command::Check, "check", WorkflowArgument::None, {Option::Input}},
    {Command::Doctor, "doctor", WorkflowArgument::Optional, {Option::Engine, Option::Json, Option::Input}},
    {Command::Plan, "plan", WorkflowArgument::Required, {Option::Engine, Option::Json, Option::Input}},
    {Command::Run,
     "run",
     WorkflowArgument::Required,
     {Option::Engine, Option::Out, Option::Input, Option::ManagedSetupOnly}},
    {Command::UgsConfig,
     "ugs-config",
     WorkflowArgument::None,
     {Option::Config, Option::DepotProject, Option::EditorArchive, Option::Modern, Option::Out}},
    help_command,
    {Command::Version, "--version", WorkflowArgument::None, {}},
};

bool is_standalone(Command command)
{
    return command == Command::Help || command == Command::Version;
}

bool accepts(const CommandSpec &command, Option option)
{
    return !is_standalone(command.command) &&
           ((option == Option::File && command.command != Command::UgsConfig) ||
            std::ranges::find(command.extra_options, option) != command.extra_options.end());
}

std::string option_usage(const OptionSpec &option)
{
    if (option.flag)
    {
        return std::string(option.spelling);
    }

    return std::string(option.spelling) + " " + std::string(option.value_name);
}

void print_help(std::ostream &out)
{
    out << executable_name;
    std::string_view separator = " ";
    for (const auto &command : command_specs)
    {
        if (is_standalone(command.command))
        {
            continue;
        }

        out << separator << command.spelling;
        separator = " | ";
        if (command.command == Command::UgsConfig)
        {
            out << ' ' << option_usage(depot_project_option) << ' ' << option_usage(editor_archive_option)
                << " [" << option_usage(config_option) << "] [--out NEW_FILE] [--modern]";
            continue;
        }

        if (command.workflow == WorkflowArgument::Required)
        {
            out << " NAME";
        }
        else if (command.workflow == WorkflowArgument::Optional)
        {
            out << " [NAME]";
        }

        for (const auto &option : option_specs)
        {
            if (option.option != Option::File && option.option != Option::Engine &&
                accepts(command, option.option))
            {
                out << " [" << option_usage(option) << ']';
                if (option.option == Option::Input)
                {
                    out << "...";
                }
            }
        }
    }

    out << "\nUse " << file_option.spelling << ' ' << file_option.value_name << " to select a definition. ";
    separator = "";
    for (const auto &command : command_specs)
    {
        if (accepts(command, Option::Engine))
        {
            out << separator << command.spelling;
            separator = "/";
        }
    }

    out << " accept " << engine_option.spelling << ' ' << engine_option.value_name
        << ".\nBuilt-in workflows: ";
    separator = "";
    for (const auto workflow : dh::builtin_workflows)
    {
        out << separator << workflow;
        separator = ", ";
    }

    out << '\n';
}

std::string workflow_name(WorkflowArgument workflow, std::span<const std::string> argv, size_t &i)
{
    const auto argc = argv.size();
    const bool has_optional_name =
        workflow == WorkflowArgument::Optional && i < argc && !std::string_view(argv[i]).starts_with('-');
    if (workflow == WorkflowArgument::Required || has_optional_name)
    {
        if (i == argc || argv[i] == json_option.spelling || std::string_view(argv[i]).empty())
        {
            throw std::invalid_argument("Expected workflow name");
        }

        return argv[i++];
    }

    return {};
}

void read_option(Options &o, const CommandSpec &spec, std::span<const std::string> argv, size_t &i,
                 std::set<Option> &seen)
{
    const auto argc = argv.size();
    std::string_view key = argv[i++];
    const auto option = std::ranges::find(option_specs, key, &OptionSpec::spelling);
    const bool known = option != std::end(option_specs);
    const bool flag = known && option->flag;
    if ((!flag && (i == argc || argv[i] == json_option.spelling)) ||
        (known && option->option != Option::Input && !seen.insert(option->option).second))
    {
        throw std::invalid_argument("Missing value or repeated option: " + std::string(key));
    }

    if (!known || !accepts(spec, option->option))
    {
        throw std::invalid_argument("Unsupported option: " + std::string(key));
    }

    if (flag)
    {
        o.*(option->flag) = true;
    }
    else if (option->option == Option::Input)
    {
        application::add_input(o.definition, argv[i++]);
    }
    else if (option->text)
    {
        o.*(option->text) = argv[i++];
    }
    else
    {
        o.*(option->destination) = fs::path(std::u8string(argv[i].begin(), argv[i].end()));
        ++i;
    }
}

Options options(std::span<const std::string> argv)
{
    const auto argc = argv.size();
    const auto command = std::ranges::find(command_specs, argc > 1 ? argv[1] : "", &CommandSpec::spelling);
    // Help and version are standalone. Other invocations keep the normal option diagnostics.
    constexpr CommandSpec unknown{Command::Unknown, "", WorkflowArgument::None, {}};
    const auto &spec = command == std::end(command_specs) || (argc != 2 && is_standalone(command->command))
                           ? unknown
                           : *command;

    Options o;
    o.command = spec.command;
    if (is_standalone(o.command))
    {
        return o;
    }

    size_t i = 2;
    o.name = workflow_name(spec.workflow, argv, i);

    std::set<Option> seen;
    while (i < argc)
    {
        read_option(o, spec, argv, i, seen);
    }

    if (o.command == Command::Doctor && o.name.empty() && o.json)
    {
        throw std::invalid_argument("Expected workflow name for doctor --json");
    }

    o.file = fs::absolute(o.file);
    return o;
}

void print_check(std::ostream &out, const application::CheckReport &report)
{
    out << "Definition valid\n";
    for (const auto &item : report.content_policies)
    {
        out << item.workflow << " package step " << item.step << ": ";
        if (item.policy)
        {
            print_content_policy(out, *item.policy, item.has_scenes, false);
        }
        else
        {
            out << "content_policy requires a runtime input";
        }

        out << '\n';
    }
}

int exit_code(Outcome outcome)
{
    switch (outcome)
    {
    case Outcome::Complete:
        return 0;
    case Outcome::Blocked:
        return 3;
    case Outcome::RestartRequired:
        return 4;
    case Outcome::Failed:
        return 1;
    }

    throw std::logic_error("Unknown application outcome");
}

int render_doctor(std::ostream &out, const DoctorPresentation &doctor, bool json)
{
    if (const auto *project = std::get_if<ProjectPresentation>(&doctor))
    {
        out << "Project " << project->report.project << '\n';
        print_engine_lifecycle(out, project->engine, false);
        if (project->report.source)
        {
            print_project_source(out, *project->report.source, false);
        }

        if (project->report.git_workspace)
        {
            print_project_source(out, *project->report.git_workspace, false);
        }

        return exit_code(project->report.outcome);
    }

    const auto &workflow = std::get<WorkflowPresentation>(doctor);
    doctor_workflow(
        out, workflow.report.plan, workflow.publication, json, workflow.engine ? &*workflow.engine : nullptr,
        workflow.report.source ? &*workflow.report.source : nullptr, workflow.managed_install_authority,
        workflow.report.git_workspace ? &*workflow.report.git_workspace : nullptr);
    return exit_code(workflow.report.outcome);
}

int dispatch(const Options &o, const Commands &app, std::ostream &out, std::ostream &error,
             void (*binary_output)())
{
    const DefinitionRequest definition{o.file, o.definition.inputs};
    const WorkflowCommand workflow{{definition, o.name}, o.engine, o.json};
    switch (o.command)
    {
    case Command::Version:
        out << executable_name << ' ' << DARKHEPHY_VERSION << '\n';
        return 0;
    case Command::Help:
        print_help(out);
        return 0;
    case Command::Init:
        out << app.init({o.file, o.project}) << '\n';
        return 0;
    case Command::Check:
        print_check(out, app.check(definition));
        return 0;
    case Command::Doctor:
        return render_doctor(out, app.doctor(workflow), o.json);
    case Command::Plan: {
        const auto report = app.plan(workflow);
        print_plan(out, report.report.plan, report.publication, o.json,
                   report.engine ? &*report.engine : nullptr,
                   report.report.source ? &*report.report.source : nullptr, report.managed_install_authority,
                   report.report.git_workspace ? &*report.report.git_workspace : nullptr);
        return exit_code(report.report.outcome);
    }
    case Command::Run:
        return exit_code(
            app.run({workflow.workflow, o.engine, o.out, o.managed_setup_only, run_reports(out, error)}));
    case Command::UgsConfig:
        if (const auto result =
                app.ugs_config({o.config, o.out, o.depot_project, o.editor_archive, o.modern}))
        {
            if (binary_output)
            {
                binary_output();
            }

            out << *result;
        }

        return 0;
    default:
        throw std::invalid_argument("Unknown command. Run " + std::string(executable_name) + " " +
                                    std::string(help_command.spelling));
    }
}
} // namespace

int command_line(std::span<const std::string> args, const application::Commands &app, std::ostream &out,
                 std::ostream &error, void (*binary_output)())
{
    try
    {
        return dispatch(options(args), app, out, error, binary_output);
    }
    catch (const application::MachineRecoveryBlocked &blocked)
    {
        out << "{\"action\":\"managed_machine_recovery\",\"scope\":\"machine\"";
        print_machine_result(out, blocked.result);
        switch (blocked.result.outcome)
        {
        case provisioning::MachineInstallOutcome::Installed:
        case provisioning::MachineInstallOutcome::Reused:
            return exit_code(Outcome::Complete);
        case provisioning::MachineInstallOutcome::RestartRequired:
            return exit_code(Outcome::RestartRequired);
        default:
            return exit_code(Outcome::Blocked);
        }
    }
    catch (const std::invalid_argument &invalid)
    {
        error << invalid.what() << '\n';
        return 2;
    }
    catch (const std::exception &failure)
    {
        error << failure.what() << '\n';
        return 3;
    }
}
} // namespace dh::cli
