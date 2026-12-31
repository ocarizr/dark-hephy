#include "render.hpp"
#include "render_names.hpp"
#include <algorithm>
#include <array>
#include <cli/command_line.hpp>
#include <iomanip>
#include <models/version.hpp>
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
constexpr int restart_required_exit_code = 4;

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

Result<std::string> workflow_name(WorkflowArgument workflow, std::span<const std::string> argv, size_t &i)
{
    const auto argc = argv.size();
    const bool has_optional_name =
        workflow == WorkflowArgument::Optional && i < argc && !std::string_view(argv[i]).starts_with('-');
    if (workflow == WorkflowArgument::Required || has_optional_name)
    {
        if (i == argc || argv[i] == json_option.spelling || std::string_view(argv[i]).empty())
        {
            return Result<std::string>::failure({ErrorCode::InvalidInput, "Expected workflow name"});
        }

        return Result<std::string>::success(argv[i++]);
    }

    return Result<std::string>::success();
}

Result<fs::path> argument_path(std::string_view text)
{
    try
    {
        return Result<fs::path>::success(std::u8string(text.begin(), text.end()));
    }
    catch (const fs::filesystem_error &error)
    {
        return Result<fs::path>::failure({ErrorCode::IoFailure, error.what()});
    }
}

Result<void> read_option(Options &o, const CommandSpec &spec, std::span<const std::string> argv, size_t &i,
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
        return Result<void>::failure(
            {ErrorCode::InvalidInput, "Missing value or repeated option: " + std::string(key)});
    }

    if (!known || !accepts(spec, option->option))
    {
        return Result<void>::failure({ErrorCode::InvalidInput, "Unsupported option: " + std::string(key)});
    }

    if (flag)
    {
        o.*(option->flag) = true;
    }
    else if (option->option == Option::Input)
    {
        return application::add_input(o.definition, argv[i++]);
    }
    else if (option->text)
    {
        o.*(option->text) = argv[i++];
    }
    else
    {
        auto path = argument_path(argv[i++]);
        if (auto *error = path.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        o.*(option->destination) = std::move(*path.value_if());
    }

    return Result<void>::success();
}

Result<Options> options(std::span<const std::string> argv)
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
        return Result<Options>::success(std::move(o));
    }

    size_t i = 2;
    auto name = workflow_name(spec.workflow, argv, i);
    if (auto *error = name.error_if())
    {
        return Result<Options>::failure(std::move(*error));
    }

    o.name = std::move(*name.value_if());

    std::set<Option> seen;
    while (i < argc)
    {
        auto read = read_option(o, spec, argv, i, seen);
        if (auto *error = read.error_if())
        {
            return Result<Options>::failure(std::move(*error));
        }
    }

    if (o.command == Command::Doctor && o.name.empty() && o.json)
    {
        return Result<Options>::failure(
            {ErrorCode::InvalidInput, "Expected workflow name for doctor --json"});
    }

    std::error_code status;
    auto absolute = fs::absolute(o.file, status);
    if (status)
    {
        return Result<Options>::failure(
            {ErrorCode::IoFailure, fs::filesystem_error("absolute", o.file, status).what()});
    }

    o.file = std::move(absolute);
    return Result<Options>::success(std::move(o));
}

Result<int> exit_code(Outcome outcome)
{
    switch (outcome)
    {
    case Outcome::Complete:
        return Result<int>::success(0);
    case Outcome::Blocked:
        return Result<int>::success(3);
    case Outcome::RestartRequired:
        return Result<int>::success(restart_required_exit_code);
    case Outcome::Failed:
        return Result<int>::success(1);
    }

    return Result<int>::failure({ErrorCode::InvalidState, "Unknown application outcome"});
}

Result<int> render_doctor(std::ostream &out, const DoctorPresentation &doctor, bool json)
{
    if (const auto *project = std::get_if<ProjectPresentation>(&doctor))
    {
        auto path = native_display_path(project->report.project);
        if (auto *error = path.error_if())
        {
            return Result<int>::failure(std::move(*error));
        }

        out << "Project " << std::quoted(*path.value_if()) << '\n';
        auto engine = print_engine_lifecycle(out, project->engine, false);
        if (auto *error = engine.error_if())
        {
            return Result<int>::failure(std::move(*error));
        }

        if (project->report.source)
        {
            auto source = print_project_source(out, *project->report.source, false);
            if (auto *error = source.error_if())
            {
                return Result<int>::failure(std::move(*error));
            }
        }

        if (project->report.git_workspace)
        {
            auto workspace = print_project_source(out, *project->report.git_workspace, false);
            if (auto *error = workspace.error_if())
            {
                return Result<int>::failure(std::move(*error));
            }
        }

        return exit_code(project->report.outcome);
    }

    const auto *presented = std::get_if<WorkflowPresentation>(&doctor);
    if (!presented)
    {
        return Result<int>::failure({ErrorCode::InvalidState, "Missing doctor presentation"});
    }

    const auto &workflow = *presented;
    auto rendered = doctor_workflow(
        out, workflow.report.plan, workflow.publication, json, workflow.engine ? &*workflow.engine : nullptr,
        workflow.report.source ? &*workflow.report.source : nullptr, workflow.managed_install_authority,
        workflow.report.git_workspace ? &*workflow.report.git_workspace : nullptr);
    if (auto *error = rendered.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    return exit_code(workflow.report.outcome);
}

Result<int> dispatch_init(const Options &o, const Commands &app, std::ostream &out)
{
    auto created = app.init({o.file, o.project});
    if (auto *error = created.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    auto path = native_display_path(*created.value_if());
    if (auto *error = path.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    out << std::quoted(*path.value_if()) << '\n';
    return Result<int>::success(0);
}

Result<int> dispatch_check(const DefinitionRequest &definition, const Commands &app, std::ostream &out)
{
    auto checked = app.check(definition);
    if (auto *error = checked.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    auto rendered = print_check(out, *checked.value_if());
    if (auto *error = rendered.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    return Result<int>::success(0);
}

Result<int> dispatch_doctor(const WorkflowCommand &workflow, const Commands &app, std::ostream &out)
{
    auto report = app.doctor(workflow);
    if (auto *error = report.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    return render_doctor(out, *report.value_if(), workflow.detailed_environment);
}

Result<int> dispatch_plan(const WorkflowCommand &workflow, const Commands &app, std::ostream &out)
{
    auto planned = app.plan(workflow);
    if (auto *error = planned.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    const auto &report = *planned.value_if();
    auto rendered =
        print_plan(out, report.report.plan, report.publication, workflow.detailed_environment,
                   report.engine ? &*report.engine : nullptr,
                   report.report.source ? &*report.report.source : nullptr, report.managed_install_authority,
                   report.report.git_workspace ? &*report.report.git_workspace : nullptr);
    if (auto *error = rendered.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    return exit_code(report.report.outcome);
}

Result<int> dispatch_run(const RunCommand &command, const Commands &app)
{
    auto outcome = app.run(command);
    if (auto *error = outcome.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    return exit_code(*outcome.value_if());
}

Result<int> dispatch_ugs_config(const UgsConfigRequest &request, const Commands &app, std::ostream &out,
                                Result<void> (*binary_output)())
{
    auto configured = app.ugs_config(request);
    if (auto *error = configured.error_if())
    {
        return Result<int>::failure(std::move(*error));
    }

    if (const auto &content = *configured.value_if())
    {
        if (binary_output)
        {
            auto binary = binary_output();
            if (auto *error = binary.error_if())
            {
                return Result<int>::failure(std::move(*error));
            }
        }

        out << *content;
    }

    return Result<int>::success(0);
}

Result<int> dispatch(const Options &o, const Commands &app, std::ostream &out, std::ostream &diagnostics,
                     Result<void> (*binary_output)())
{
    const DefinitionRequest definition{o.file, o.definition.inputs};
    const WorkflowCommand workflow{{definition, o.name}, o.engine, o.json};
    switch (o.command)
    {
    case Command::Version:
        out << executable_name << ' ' << DARKHEPHY_VERSION << '\n';
        return Result<int>::success(0);
    case Command::Help:
        print_help(out);
        return Result<int>::success(0);
    case Command::Init:
        return dispatch_init(o, app, out);
    case Command::Check:
        return dispatch_check(definition, app, out);
    case Command::Doctor:
        return dispatch_doctor(workflow, app, out);
    case Command::Plan:
        return dispatch_plan(workflow, app, out);
    case Command::Run:
        return dispatch_run(
            {workflow.workflow, o.engine, o.out, o.managed_setup_only, run_reports(out, diagnostics)}, app);
    case Command::UgsConfig:
        return dispatch_ugs_config({o.config, o.out, o.depot_project, o.editor_archive, o.modern}, app, out,
                                   binary_output);
    default:
        return Result<int>::failure({ErrorCode::InvalidInput, "Unknown command. Run " +
                                                                  std::string(executable_name) + " " +
                                                                  std::string(help_command.spelling)});
    }
}

int diagnostic(std::ostream &out, const Error &error)
{
    out << error.message << '\n' << std::flush;
    return error.code == ErrorCode::InvalidInput ? 2 : 3;
}
} // namespace

int command_line(std::span<const std::string> args, const application::Commands &app, std::ostream &out,
                 std::ostream &diagnostics, Result<void> (*binary_output)())
{
    const auto selected = options(args);
    if (const auto *failure = selected.error_if())
    {
        return diagnostic(diagnostics, *failure);
    }

    const auto result = dispatch(*selected.value_if(), app, out, diagnostics, binary_output);
    out.flush();
    if (const auto *failure = result.error_if())
    {
        return diagnostic(diagnostics, *failure);
    }

    const int status = *result.value_if();
    diagnostics.flush();
    if (!out || !diagnostics)
    {
        const int output_failure =
            diagnostic(diagnostics, {ErrorCode::IoFailure, "Cannot write command output"});
        return status == restart_required_exit_code ? status : output_failure;
    }

    return status;
}
} // namespace dh::cli
