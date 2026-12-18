#include "cli_publication.hpp"
#include "cli_secret.hpp"
#include "dependency_inspection.hpp"
#include "language.hpp"
#include "paths.hpp"
#include "provisioning.hpp"
#include "unreal.hpp"
#include "unreal_detail.hpp"
#include "unreal_environment.hpp"
#include "unreal_package.hpp"
#include "version.hpp"
#include "workflow.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>
#include <utility>
#ifdef _WIN32
#define NOMINMAX
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace dh::cli
{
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
constexpr auto engine_root_environment = "DARKHEPHY_ENGINE_ROOT";
constexpr auto run_directory = "runs";
constexpr auto environment_report_filename = "environment.json";
constexpr auto source_setup_directory = "source-setup";
constexpr auto tool_variable_prefix = "DARKHEPHY_TOOL_";
constexpr auto sdk_variable_prefix = "DARKHEPHY_SDK_";
constexpr auto step_directory_prefix = "step-";
#ifdef _WIN32
constexpr auto ugs_resume_receipt = "DARKHEPHY_UGS_RESUME_RECEIPT";
constexpr auto ugs_resume_sha256 = "DARKHEPHY_UGS_RESUME_SHA256";
#endif
constexpr dh::EngineAdapter adapters[]{dh::unreal_adapter};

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
    Inputs inputs;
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

void print_help()
{
    std::cout << executable_name;
    std::string_view separator = " ";
    for (const auto &command : command_specs)
    {
        if (is_standalone(command.command))
        {
            continue;
        }

        std::cout << separator << command.spelling;
        separator = " | ";
        if (command.command == Command::UgsConfig)
        {
            std::cout << ' ' << option_usage(depot_project_option) << ' '
                      << option_usage(editor_archive_option) << " [" << option_usage(config_option)
                      << "] [--out NEW_FILE] [--modern]";
            continue;
        }

        if (command.workflow == WorkflowArgument::Required)
        {
            std::cout << " NAME";
        }
        else if (command.workflow == WorkflowArgument::Optional)
        {
            std::cout << " [NAME]";
        }

        for (const auto &option : option_specs)
        {
            if (option.option != Option::File && option.option != Option::Engine &&
                accepts(command, option.option))
            {
                std::cout << " [" << option_usage(option) << ']';
                if (option.option == Option::Input)
                {
                    std::cout << "...";
                }
            }
        }
    }

    std::cout << "\nUse " << file_option.spelling << ' ' << file_option.value_name
              << " to select a definition. ";
    separator = "";
    for (const auto &command : command_specs)
    {
        if (accepts(command, Option::Engine))
        {
            std::cout << separator << command.spelling;
            separator = "/";
        }
    }

    std::cout << " accept " << engine_option.spelling << ' ' << engine_option.value_name
              << ".\nBuilt-in workflows: ";
    separator = "";
    for (const auto workflow : dh::builtin_workflows)
    {
        std::cout << separator << workflow;
        separator = ", ";
    }

    std::cout << '\n';
}

Options options(int argc, char **argv)
{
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

    int i = 2;
    const bool has_optional_name = spec.workflow == WorkflowArgument::Optional && i < argc &&
                                   !std::string_view(argv[i]).starts_with('-');
    if (spec.workflow == WorkflowArgument::Required || has_optional_name)
    {
        if (i == argc || argv[i] == json_option.spelling || std::string_view(argv[i]).empty())
        {
            throw std::invalid_argument("Expected workflow name");
        }

        o.name = argv[i++];
    }

    std::set<Option> seen;
    while (i < argc)
    {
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
            add_input(o.inputs, argv[i++]);
        }
        else if (option->text)
        {
            o.*(option->text) = argv[i++];
        }
        else
        {
            o.*(option->destination) = dh::from_utf8(argv[i++]);
        }
    }

    if (o.command == Command::Doctor && o.name.empty() && o.json)
    {
        throw std::invalid_argument("Expected workflow name for doctor --json");
    }

    o.file = fs::absolute(o.file);
    return o;
}

void init(const Options &o)
{
    if (fs::exists(o.file))
    {
        throw std::invalid_argument("Definition already exists");
    }

    auto project = o.project;
    if (project.empty())
    {
        for (auto it = fs::recursive_directory_iterator(o.file.parent_path());
             it != fs::recursive_directory_iterator(); ++it)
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
                    throw std::invalid_argument("Multiple projects; select " + option_usage(project_option));
                }

                project = it->path();
            }
        }
    }

    if (project.extension() != dh::unreal_project_extension || !fs::is_regular_file(project))
    {
        throw std::invalid_argument("Select an existing " + std::string(dh::unreal_project_extension) +
                                    " with " + option_usage(project_option));
    }

    auto bytes = fs::relative(project, o.file.parent_path()).generic_u8string();
    std::ostringstream quoted_path;
    quoted_path << std::quoted(std::string(bytes.begin(), bytes.end()));
    auto project_literal = quoted_path.str();
    for (auto marker = project_literal.find("${"); marker != std::string::npos;
         marker = project_literal.find("${", marker + 3))
    {
        project_literal.insert(marker, 1, '\\');
    }

    std::ostringstream definition;
    definition << "format 2\nengine " << dh::unreal_provider << " { project = " << project_literal << " }\n";
    auto data = definition.str();
    dh::parse(data);
#ifdef _WIN32
    FILE *out = _wfopen(o.file.c_str(), L"wbx");
#else
    FILE *out = std::fopen(o.file.c_str(), "wbx");
#endif
    if (!out)
    {
        throw std::runtime_error("Cannot create definition");
    }

    auto count = std::fwrite(data.data(), 1, data.size(), out);
    if (std::fclose(out) != 0 || count != data.size())
    {
        throw std::runtime_error("Incomplete definition write");
    }

    std::cout << o.file << '\n';
}

void print_scene(const dh::ResolvedScene &scene)
{
    std::cout << "{\"name\":" << std::quoted(scene.name) << ",\"asset_id\":" << std::quoted(scene.asset_id)
              << '}';
}

void print_content_policy(const ResolvedContentPolicy &selection, bool has_scenes, bool json)
{
    const auto &policy = selection.policy;
    const auto editor = content::severity_name(policy.editor_content);
    const auto restricted = content::severity_name(policy.restricted_content);
    const std::string_view enforcement = has_scenes ? "qualified_package" : "requires_explicit_scenes";
    if (json)
    {
        std::cout << "{\"name\":" << artifacts::json_string(selection.name)
                  << ",\"editor_content\":" << std::quoted(editor)
                  << ",\"restricted_content\":" << std::quoted(restricted)
                  << ",\"enforcement\":" << std::quoted(enforcement);
        if (policy.unlisted_maps != content::Severity::Ignore)
        {
            std::cout << ',' << std::quoted(content::unlisted_maps_field) << ':'
                      << std::quoted(content::severity_name(policy.unlisted_maps));
        }
    }
    else
    {
        std::cout << "content_policy @" << selection.name << " (editor_content = " << editor
                  << ", restricted_content = " << restricted;
        if (policy.unlisted_maps != content::Severity::Ignore)
        {
            std::cout << ", " << content::unlisted_maps_field << " = "
                      << content::severity_name(policy.unlisted_maps);
        }
    }

    const auto print_paths = [&](std::string_view field, const std::vector<std::string> &paths) {
        if (json)
        {
            std::cout << ',' << std::quoted(field) << ':';
        }
        else
        {
            std::cout << ", " << field << " = ";
        }

        std::cout << '[';
        std::string_view separator;
        for (const auto &path : paths)
        {
            std::cout << separator << artifacts::json_string(path);
            separator = ",";
        }

        std::cout << ']';
    };
    print_paths(content::restricted_paths_field, policy.restricted_paths);
    print_paths(content::allowed_paths_field, policy.allowed_paths);
    if (json)
    {
        std::cout << '}';
    }
    else
    {
        std::cout << "; enforcement " << enforcement << ')';
    }
}

void print_package_options(const dh::ResolvedPackageOptions &options)
{
    std::string_view separator;
    std::cout << ",\"package\":{";
    if (!options.scenes.empty())
    {
        std::cout << "\"scenes\":[";
        for (const auto &scene : options.scenes)
        {
            std::cout << separator;
            print_scene(scene);
            separator = ",";
        }

        std::cout << ']';
    }

    if (options.boot)
    {
        std::cout << separator << "\"boot\":";
        print_scene(*options.boot);
        separator = ",";
    }

    if (options.strict)
    {
        std::cout << separator << "\"strict\":" << (*options.strict ? "true" : "false");
        separator = ",";
    }

    if (options.name)
    {
        std::cout << separator << "\"name\":" << artifacts::json_string(*options.name);
        separator = ",";
    }

    if (options.content_policy)
    {
        std::cout << separator << "\"content_policy\":";
        print_content_policy(*options.content_policy, !options.scenes.empty(), true);
        separator = ",";
    }

    if (options.container)
    {
        std::string_view mode = "project_default";
        if (*options.container == dh::PackageContainer::Pak)
        {
            mode = "pak";
        }
        else if (*options.container == dh::PackageContainer::IoStore)
        {
            mode = "iostore";
        }

        std::cout << separator << "\"container\":" << artifacts::json_string(mode);
        separator = ",";
    }

    if (options.archive)
    {
        const auto path = std::string(artifacts::zip_export_directory) + "/" +
                          artifacts::zip_filename(options.name.value());
        std::cout << separator << "\"archive\":{\"format\":\"zip\",\"path\":" << artifacts::json_string(path)
                  << '}';
    }

    std::cout << '}';
}

std::string path_utf8(const fs::path &path)
{
    const auto bytes = path.generic_u8string();
    return {bytes.begin(), bytes.end()};
}

std::string_view dependency_scope_name(DependencyScope scope)
{
    switch (scope)
    {
    case DependencyScope::Machine:
        return "machine";
    case DependencyScope::Checkout:
        return "checkout";
    case DependencyScope::Worker:
        return "worker";
    }

    throw std::logic_error("Unknown dependency scope");
}

void print_dependency(const DependencyInspection &dependency)
{
    const auto &id = dependency.id;
    const auto &result = dependency.inspection;
    std::cout << environment::state_name(result.state) << ' ' << environment::kind_name(id.kind) << ' '
              << id.name << " (required " << environment::version_text(result.required);
    if (result.detected.version)
    {
        std::cout << ", detected " << environment::version_text(*result.detected.version);
    }

    std::cout << "): " << result.detected.detail;
}

void print_environment(const EnvironmentPlan &plan, bool json)
{
    if (plan.status == EnvironmentPlanStatus::Uninspected)
    {
        return;
    }

    if (!json)
    {
        std::cout << "environment " << plan.recipe;
        if (plan.recipe_version)
        {
            std::cout << " version " << *plan.recipe_version;
        }

        std::cout << " (" << status_name(plan.status) << ")\n";
        if (!plan.reason.empty())
        {
            std::cout << "  " << plan.reason << '\n';
        }

        for (const auto &entry : plan.requirements)
        {
            std::cout << "  " << disposition_name(entry.disposition) << ' ';
            print_dependency(entry.dependency);
            if (!entry.reason.empty())
            {
                std::cout << ". " << entry.reason;
            }

            std::cout << '\n';
        }

        return;
    }

    using artifacts::json_string;
    std::cout << ",\"environment\":{\"recipe\":" << json_string(plan.recipe)
              << ",\"status\":" << json_string(status_name(plan.status));
    if (plan.recipe_version)
    {
        std::cout << ",\"recipe_version\":" << *plan.recipe_version;
    }

    if (!plan.reason.empty())
    {
        std::cout << ",\"reason\":" << json_string(plan.reason);
    }

    std::cout << ",\"requirements\":[";
    std::string_view separator;
    for (const auto &entry : plan.requirements)
    {
        const auto &id = entry.dependency.id;
        const auto &inspection = entry.dependency.inspection;
        std::cout << separator << "{\"kind\":" << json_string(environment::kind_name(id.kind))
                  << ",\"name\":" << json_string(id.name)
                  << ",\"required_version\":" << json_string(environment::version_text(inspection.required))
                  << ",\"inspection\":" << json_string(environment::state_name(inspection.state))
                  << ",\"disposition\":" << json_string(disposition_name(entry.disposition))
                  << ",\"detail\":" << json_string(inspection.detected.detail);
        if (entry.dependency.scope != DependencyScope::Worker)
        {
            std::cout << ",\"scope\":" << json_string(dependency_scope_name(entry.dependency.scope));
        }

        if (inspection.detected.version)
        {
            std::cout << ",\"detected_version\":"
                      << json_string(environment::version_text(*inspection.detected.version));
        }

        if (!entry.reason.empty())
        {
            std::cout << ",\"reason\":" << json_string(entry.reason);
        }

        std::cout << '}';
        separator = ",";
    }

    std::cout << "]}";
}

void print_setup(const EnvironmentPlan &plan, bool json)
{
    const auto authority = !plan.machine_installs.empty() && provisioning::has_machine_install_authority()
                               ? "administrator_available"
                               : "administrator_required";
    if (!json)
    {
        if (plan.status == EnvironmentPlanStatus::Ready)
        {
            std::cout << "  No preparation needed\n";
        }

        for (const auto &action : plan.engine_setup)
        {
            std::cout << "  prepare " << action.name << " using " << path_utf8(action.source);
            for (const auto &argument : action.arguments)
            {
                std::cout << ' ' << argument;
            }

            std::cout << '\n';
        }

        for (const auto &action : plan.machine_installs)
        {
            const auto &scope = action.install.scope;
            std::cout << "  install_machine_prerequisite " << action.recipe << " revision " << scope.revision
                      << " (" << provisioning::platform_name(scope.platform) << ", machine, "
                      << provisioning::component_name(scope.component) << ' '
                      << environment::version_text(action.install.version) << ", permissions "
                      << action.permission << ", restart possible, execution authority " << authority
                      << ")\n";
        }

        for (const auto &action : plan.actions)
        {
            std::cout << "  " << provisioning::action_name(action.provider) << ' '
                      << environment::kind_name(action.id.kind) << ' ' << action.id.name << ' '
                      << environment::version_text(action.version) << " (read " << path_utf8(action.source)
                      << (provisioning::executes_payload(action.provider) ? ", execute installer" : "")
                      << ", write " << path_utf8(action.destination) << ")\n";
        }

        return;
    }

    using artifacts::json_string;
    std::cout << ",\"setup\":{\"actions\":[";
    std::string_view separator;
    for (const auto &action : plan.engine_setup)
    {
        std::cout << separator << "{\"action\":\"source_engine\",\"name\":" << json_string(action.name)
                  << ",\"scope\":\"checkout\",\"effects\":[\"read\",\"write\",\"execute\"],\"source\":"
                  << json_string(path_utf8(action.source)) << ",\"arguments\":[";
        std::string_view argument_separator;
        for (const auto &argument : action.arguments)
        {
            std::cout << argument_separator << json_string(argument);
            argument_separator = ",";
        }

        std::cout << "]}";
        separator = ",";
    }

    for (const auto &action : plan.machine_installs)
    {
        const auto &scope = action.install.scope;
        std::cout << separator
                  << "{\"action\":\"install_machine_prerequisite\",\"recipe\":" << json_string(action.recipe)
                  << ",\"revision\":" << json_string(std::to_string(scope.revision))
                  << ",\"platform\":" << json_string(provisioning::platform_name(scope.platform))
                  << ",\"scope\":\"machine\",\"components\":["
                  << json_string(provisioning::component_name(scope.component))
                  << "],\"version\":" << json_string(environment::version_text(action.install.version))
                  << ",\"permissions\":[" << json_string(action.permission)
                  << "],\"restart_possible\":" << (action.restart_possible ? "true" : "false")
                  << ",\"execution_authority\":" << json_string(authority)
                  << ",\"effects\":[\"read\",\"write\",\"execute\"],\"source\":"
                  << json_string(path_utf8(action.install.payload.file))
                  << ",\"sha256\":" << json_string(action.install.payload.sha256);
        if (!action.install.layout_sha256.empty())
        {
            std::cout << ",\"layout_sha256\":" << json_string(action.install.layout_sha256);
        }

        std::cout << '}';
        separator = ",";
    }

    for (const auto &action : plan.actions)
    {
        std::cout << separator << "{\"action\":" << json_string(provisioning::action_name(action.provider))
                  << ",\"kind\":" << json_string(environment::kind_name(action.id.kind))
                  << ",\"name\":" << json_string(action.id.name)
                  << ",\"version\":" << json_string(environment::version_text(action.version))
                  << ",\"effects\":[\"read\",\"write\""
                  << (provisioning::executes_payload(action.provider) ? ",\"execute\"" : "")
                  << "],\"source\":" << json_string(path_utf8(action.source))
                  << ",\"destination\":" << json_string(path_utf8(action.destination));
        if (action.provider != provisioning::Provider::StagedDirectory)
        {
            std::cout << ",\"sha256\":" << json_string(action.identity);
        }

        std::cout << '}';
        separator = ",";
    }

    std::cout << "]}";
}

bool has_qualified_build(std::span<const ResolvedStep> steps)
{
    return std::ranges::any_of(steps, [](const auto &step) { return step.build && step.build->target; });
}

void print_build(const ResolvedBuild &resolved, bool json)
{
    const auto &spec = resolved.specification;
    const auto role = build::role_name(spec.role);
    const auto configuration = build::configuration_name(spec.configuration);
    const auto platform = build::platform_name(spec.platform);
    if (json)
    {
        using artifacts::json_string;
        std::cout << ",\"build\":{\"role\":" << json_string(role)
                  << ",\"configuration\":" << json_string(configuration)
                  << ",\"platform\":" << json_string(platform);
        if (resolved.target)
        {
            std::cout << ",\"target\":" << json_string(*resolved.target);
        }

        if (resolved.editor_code_changelist)
        {
            std::cout << ",\"editor_code_changelist\":" << *resolved.editor_code_changelist;
        }

        std::cout << '}';
    }
    else
    {
        std::cout << ' ' << role << ' ' << configuration << " for " << platform;
        if (resolved.target)
        {
            std::cout << " -> " << *resolved.target;
        }
    }
}

void print_engine_lifecycle(const UnrealEngineLifecycle &engine, bool json)
{
    using artifacts::json_string;
    const auto distribution = unreal_distribution_name(engine.distribution);
    const auto state = unreal_engine_state_name(engine.state);
    const std::array files{
        std::pair{"project_files", &engine.project_files},     std::pair{"editor", &engine.editor},
        std::pair{"editor_command", &engine.editor_command},   std::pair{"build_tool", &engine.build_tool},
        std::pair{"automation_tool", &engine.automation_tool},
    };
    const std::array blockers{
        std::pair{"metadata", &engine.metadata_blocker}, std::pair{"source", &engine.source_blocker},
        std::pair{"compile", &engine.compile_blocker},   std::pair{"editor command", &engine.launch_blocker},
        std::pair{"package", &engine.package_blocker},
    };
    if (json)
    {
        std::cout << ",\"engine_lifecycle\":{\"root\":" << json_string(path_utf8(engine.root))
                  << ",\"distribution\":" << json_string(distribution) << ",\"state\":" << json_string(state);
        if (engine.changelist)
        {
            std::cout << ",\"changelist\":" << *engine.changelist;
        }

        if (engine.source_revision)
        {
            std::cout << ",\"source_revision\":" << json_string(*engine.source_revision);
        }

        if (engine.perforce_import)
        {
            std::cout << ",\"source_provider\":\"perforce\",\"import_changelist\":"
                      << engine.perforce_import->change << ",\"attestation_sha256\":"
                      << json_string(engine.perforce_import->attestation_sha256);
        }

        if (engine.editor_build_id)
        {
            std::cout << ",\"editor_build_id\":" << json_string(*engine.editor_build_id);
        }

        for (const auto &[name, file] : files)
        {
            std::cout << ',' << json_string(name) << ':'
                      << (file->empty() ? "null" : json_string(path_utf8(*file)));
        }

        std::cout << ",\"dotnet_hosts\":[";
        std::string_view separator;
        for (const auto &path : engine.dotnet_hosts)
        {
            std::cout << separator << json_string(path_utf8(path));
            separator = ",";
        }

        std::cout << "],\"blockers\":{";
        separator = "";
        for (const auto &[name, blocker] : blockers)
        {
            if (!blocker->empty())
            {
                std::cout << separator << json_string(name) << ':' << json_string(*blocker);
                separator = ",";
            }
        }

        std::cout << "}}";
        return;
    }

    std::cout << "Engine " << distribution << ' ' << state << " (" << path_utf8(engine.root) << ')';
    if (engine.changelist)
    {
        std::cout << " CL " << *engine.changelist;
    }

    if (engine.editor_build_id)
    {
        std::cout << " / BuildId " << *engine.editor_build_id;
    }

    if (engine.source_revision)
    {
        std::cout << " revision " << *engine.source_revision;
    }

    if (engine.perforce_import)
    {
        std::cout << " from Perforce import CL " << engine.perforce_import->change;
    }

    std::cout << '\n';
    for (const auto &[name, file] : files)
    {
        if (!file->empty())
        {
            std::cout << name << ' ' << path_utf8(*file) << '\n';
        }
    }

    for (const auto &path : engine.dotnet_hosts)
    {
        std::cout << "Bundled .NET " << path_utf8(path) << '\n';
    }

    for (const auto &[name, blocker] : blockers)
    {
        if (!blocker->empty())
        {
            std::cout << name << " requires attention. " << *blocker << '\n';
        }
    }
}

void print_project_source(const source_control::Snapshot &snapshot, bool json)
{
    const auto state = source_control::state_name(snapshot.state);
    if (json)
    {
        std::cout << ",\"project_source\":{\"provider\":\"perforce\",\"state\":"
                  << artifacts::json_string(state);
        if (snapshot.change)
        {
            std::cout << ",\"changelist\":" << *snapshot.change;
        }

        if (snapshot.code_change)
        {
            std::cout << ",\"code_changelist\":" << *snapshot.code_change;
        }

        if (!snapshot.diagnostic.empty())
        {
            std::cout << ",\"diagnostic\":" << artifacts::json_string(snapshot.diagnostic);
        }

        std::cout << '}';
        return;
    }

    std::cout << "Perforce project source " << state;
    if (snapshot.change)
    {
        std::cout << " at CL " << *snapshot.change;
    }

    if (snapshot.code_change)
    {
        std::cout << ", code CL " << *snapshot.code_change;
    }

    if (!snapshot.diagnostic.empty())
    {
        std::cout << ". " << snapshot.diagnostic;
    }

    std::cout << '\n';
}

void print_plan(const dh::ResolvedPlan &plan, const Destinations &destinations, bool json,
                const UnrealEngineLifecycle *engine = nullptr,
                const source_control::Snapshot *source = nullptr)
{
    const bool show_build_specs = has_qualified_build(plan.steps());
    if (!json)
    {
        if (engine)
        {
            print_engine_lifecycle(*engine, false);
        }

        if (source)
        {
            print_project_source(*source, false);
        }

        print_environment(plan.environment(), false);
        if (show_build_specs)
        {
            std::cout << "host " << host_target_name(plan.host()) << '\n';
        }

        for (const auto &step : plan.steps())
        {
            std::cout << dh::operation_name(step.operation);
            if (show_build_specs && step.build)
            {
                print_build(*step.build, false);
            }

            if (step.package.content_policy)
            {
                std::cout << ' ';
                print_content_policy(*step.package.content_policy, !step.package.scenes.empty(), false);
            }

            if (const auto &bundle = step.editor_bundle)
            {
                std::cout << " ugs build step " << bundle->build_step << " -> "
                          << artifacts::zip_filename(bundle->name);
                if (bundle->source)
                {
                    std::cout << " (code CL " << bundle->source->code_change << ')';
                }
            }

            if (step.ugs_update)
            {
                std::cout << " -> " << artifacts::ugs_zip_name(*step.ugs_update);
            }

            if (step.perforce_publish)
            {
                const auto &effect = *step.perforce_publish;
                std::cout << " ZIP step " << effect.producer_step << " -> @" << effect.store << " ("
                          << effect.depot_path << ')';
            }

            if (step.package.archive)
            {
                std::cout << " -> " << artifacts::zip_export_directory << '/'
                          << artifacts::zip_filename(step.package.name.value());
            }

            if (step.publish)
            {
                const auto &effect = *step.publish;
                std::cout << " package step " << effect.package_step << " -> " << effect.request.store << " ("
                          << (effect.http ? "http"
                                          : path_utf8(destinations.directories.at(effect.request.store)))
                          << ')';
                if (const auto &archive = effect.request.archive)
                {
                    std::cout << " ZIP ("
                              << (archive->transfer == artifacts::DirectoryTransfer::Move ? "move" : "copy")
                              << (archive->latest ? ", latest)" : ")");
                }

                print_build(*plan.steps()[effect.package_step - 1].build, false);
                std::cout << " (" << effect.request.planned_build.engine << ' '
                          << build::architecture_name(effect.request.planned_build.architecture) << ')';
            }

            std::cout << '\n';
            if (step.operation == Operation::Setup)
            {
                print_setup(plan.environment(), false);
            }
        }

        return;
    }

    std::cout << "{\"workflow\":" << std::quoted(plan.workflow())
              << ",\"engine_provider\":" << std::quoted(plan.engine().provider)
              << ",\"host_target\":" << std::quoted(dh::host_target_name(plan.host()));
    if (engine)
    {
        print_engine_lifecycle(*engine, true);
    }

    if (source)
    {
        print_project_source(*source, true);
    }

    print_environment(plan.environment(), true);
    std::cout << ",\"steps\":[";
    std::string_view separator;
    for (const auto &step : plan.steps())
    {
        std::cout << separator << "{\"operation\":" << std::quoted(dh::operation_name(step.operation))
                  << ",\"required_capabilities\":[";
        std::string_view capability_separator;
        for (const auto capability : step.required_capabilities)
        {
            // Retain the format 1 wire label for the project-default package.
            const auto name = capability == Capability::Packaging && step.build && !step.build->target
                                  ? "development_package"
                                  : dh::capability_name(capability);
            std::cout << capability_separator << std::quoted(name);
            capability_separator = ",";
        }

        std::cout << ']';
        if (show_build_specs && step.build)
        {
            print_build(*step.build, true);
        }

        if (!step.package.scenes.empty() || step.package.boot || step.package.strict || step.package.name ||
            step.package.content_policy)
        {
            print_package_options(step.package);
        }

        if (const auto &bundle = step.editor_bundle)
        {
            std::cout << ",\"editor_bundle\":{\"format\":\"ugs\",\"build_step\":" << bundle->build_step
                      << ",\"filename\":" << artifacts::json_string(artifacts::zip_filename(bundle->name));
            if (bundle->source)
            {
                std::cout << ",\"stream_changelist\":" << bundle->source->stream_change
                          << ",\"code_changelist\":" << bundle->source->code_change;
            }

            std::cout << '}';
        }

        if (step.ugs_update)
        {
            std::cout << ",\"ugs_update\":{\"filename\":"
                      << artifacts::json_string(artifacts::ugs_zip_name(*step.ugs_update)) << ",\"channel\":"
                      << artifacts::json_string(*step.ugs_update == artifacts::UgsChannel::Live ? "live"
                                                                                                : "preview")
                      << '}';
        }

        if (step.perforce_publish)
        {
            const auto &effect = *step.perforce_publish;
            std::cout << ",\"publish\":{\"effect\":\"write\",\"provider\":\"perforce\",\"to\":"
                      << artifacts::json_string(effect.store)
                      << ",\"path\":" << artifacts::json_string(effect.depot_path)
                      << ",\"producer_step\":" << effect.producer_step << '}';
        }

        if (step.publish)
        {
            const auto &effect = *step.publish;
            std::cout << ",\"publish\":{\"effect\":\"write\",\"provider\":"
                      << (effect.http ? "\"http\"" : "\"directory\"")
                      << ",\"to\":" << dh::artifacts::json_string(effect.request.store);
            if (const auto destination = destinations.directories.find(effect.request.store);
                destination != destinations.directories.end())
            {
                std::cout << ",\"path\":" << dh::artifacts::json_string(path_utf8(destination->second));
            }

            if (const auto &archive = effect.request.archive)
            {
                std::cout << ",\"archive\":\"zip\",\"transfer\":"
                          << artifacts::json_string(
                                 archive->transfer == artifacts::DirectoryTransfer::Move ? "move" : "copy")
                          << ",\"latest\":" << (archive->latest ? "true" : "false");
            }

            if (effect.credential)
            {
                std::cout << ",\"credential\":" << artifacts::json_string(effect.credential->name);
            }

            std::cout << ",\"package_step\":" << effect.package_step
                      << ",\"identity\":" << artifacts::identity_json(effect.request.planned_build);
            if (effect.request.logical_name)
            {
                std::cout << ",\"name\":" << artifacts::json_string(*effect.request.logical_name);
            }

            std::cout << '}';
        }

        if (step.operation == Operation::Setup)
        {
            print_setup(plan.environment(), true);
        }

        std::cout << '}';
        separator = ",";
    }

    std::cout << "]}\n";
}

struct InstalledUnreal
{
    fs::path project;
    dh::UnrealTools tools;
};

fs::path engine_root(const Options &o)
{
    if (!o.engine.empty())
    {
        return o.engine;
    }

    if (auto *path = std::getenv(engine_root_environment))
    {
        return dh::from_utf8(path);
    }

    return {};
}

fs::path require_engine_root(const Options &o)
{
    const auto engine = engine_root(o);
    if (engine.empty())
    {
        throw std::runtime_error("Set " + std::string(engine_root_environment) + " or pass " +
                                 option_usage(engine_option));
    }

    return fs::absolute(engine);
}

fs::path unreal_project(const Options &o, const EngineResource &resource)
{
    return o.file.parent_path() / dh::from_utf8(resource.project);
}

const ResolvedEditorBundle *ugs_build(std::span<const ResolvedStep> steps, size_t ordinal)
{
    const auto matching = std::ranges::find_if(steps, [ordinal](const auto &step) {
        return step.editor_bundle && step.editor_bundle->build_step == ordinal;
    });
    return matching == steps.end() ? nullptr : &*matching->editor_bundle;
}

std::string source_operation_blocker(const UnrealEngineLifecycle &engine, std::span<const ResolvedStep> steps)
{
    if (engine.distribution != UnrealBuildDistribution::SourceBuilt)
    {
        return {};
    }

    std::string result;
    for (const auto &step : steps)
    {
        if (ugs_build(steps, static_cast<size_t>(&step - steps.data()) + 1))
        {
            continue;
        }

        const auto operation = step.operation;
        const std::string *blocker = nullptr;
        if (operation == Operation::Package)
        {
            blocker = &engine.package_blocker;
        }
        else if (operation == Operation::Build || operation == Operation::BuildEditor)
        {
            blocker = &engine.compile_blocker;
            if (operation == Operation::BuildEditor && blocker->empty() && engine.automation_tool.empty())
            {
                static const std::string automation = "Build AutomationTool and verify AutomationTool.dll";
                blocker = &automation;
            }
        }
        else if (operation == Operation::Validate || operation == Operation::Test)
        {
            blocker = &engine.launch_blocker;
        }

        if (blocker && !blocker->empty())
        {
            if (!result.empty())
            {
                result += ". ";
            }

            result += std::string(operation_name(operation)) + " requires source engine tools. " + *blocker;
        }
    }

    if (!result.empty() && supports_unreal_source_setup(current_host_target()))
    {
        result += ". A pipeline beginning with setup can prepare source tools";
    }

    return result;
}

InstalledUnreal locate_unreal(const Options &o, const dh::EngineResource &resource, dh::HostTarget host,
                              std::span<const dh::ResolvedStep> steps = {})
{
    auto project = unreal_project(o, resource);
    if (project.extension() != dh::unreal_project_extension || !fs::is_regular_file(project))
    {
        throw std::runtime_error("Missing Unreal project: " + project.string());
    }

    const auto root = require_engine_root(o);
    const auto engine = inspect_unreal_engine(root, host);
    if (engine.distribution == UnrealBuildDistribution::SourceBuilt)
    {
        const auto blocker = source_operation_blocker(engine, steps);
        if (!blocker.empty())
        {
            throw std::runtime_error(blocker);
        }

        const auto dotnet = engine.dotnet_hosts.size() == 1 ? engine.dotnet_hosts.front() : fs::path{};
        return {std::move(project), {engine.editor_command, dotnet, engine.automation_tool, root}};
    }

    const bool program_only = !steps.empty() && std::ranges::all_of(steps, [](const auto &step) {
        return step.required_capabilities.empty() ||
               (step.operation == dh::Operation::Build && step.build &&
                step.build->specification.role == dh::build::BuildRole::Program);
    });
    return {std::move(project), program_only ? dh::locate_program_tools(root, host) : dh::locate(root, host)};
}

const environment::ResolvedEnvironment &require_resolved(const environment::Resolution &resolution)
{
    if (const auto *resolved = std::get_if<environment::ResolvedEnvironment>(&resolution))
    {
        return *resolved;
    }

    if (const auto *conflict = std::get_if<environment::VersionConflict>(&resolution))
    {
        throw std::invalid_argument(
            "Conflicting versions for " + std::string(environment::kind_name(conflict->id.kind)) + " '" +
            conflict->id.name + "' in environments '" + conflict->first.recipe.name + "' (" +
            environment::version_text(conflict->first.versions) + ") and '" + conflict->second.recipe.name +
            "' (" + environment::version_text(conflict->second.versions) + ")");
    }

    if (const auto *recipe = std::get_if<environment::RecipeConflict>(&resolution))
    {
        std::string path;
        for (const auto &entry : recipe->path)
        {
            if (!path.empty())
            {
                path += " -> ";
            }

            path += entry.name;
        }

        const auto issue = recipe->issue == environment::RecipeIssue::cycle
                               ? "Environment inheritance cycle: "
                           : recipe->issue == environment::RecipeIssue::missing ? "Unknown environment in: "
                                                                                : "Duplicate environment: ";
        throw std::invalid_argument(issue + path);
    }

    throw std::logic_error("Unexpected refinement in a workflow environment");
}

EnvironmentInspection inspect_workflow_environment(const Options &o, const Definition &file,
                                                   const WorkflowEnvironment &selected, bool preview,
                                                   bool source_setup = false,
                                                   const UnrealEngineLifecycle *source_engine = nullptr,
                                                   std::span<const EngineSetupAction> checkout_actions = {})
{
    auto catalog = environment_recipes(file);
    const environment::RecipeId engine_default{std::string(engine_default_environment)};
    const environment::RecipeId recipe{std::string(selected.recipe)};
    catalog.push_back({engine_default, {}, {}, {}, {}});
    auto resolution = environment::resolve(catalog, std::span(&recipe, 1));
    require_resolved(resolution);
    catalog.pop_back();

    EnvironmentInspection evidence;
    auto dotnet_scope = UnrealDotnetScope::Host;
    fs::path engine;
    if (!source_setup && !selected.capabilities.empty() && uses_engine_environment(catalog, selected.recipe))
    {
        try
        {
            engine = require_engine_root(o);
            auto scoped = selected;
            std::vector<Capability> capabilities(selected.capabilities.begin(), selected.capabilities.end());
            const auto builds_checkout_target = std::ranges::any_of(checkout_actions, [](const auto &action) {
                return action.name == unreal_requirements::unreal_editor ||
                       action.name == unreal_requirements::unreal_shader_compile_worker;
            });
            if (builds_checkout_target)
            {
                capabilities.push_back(Capability::Compilation);
                scoped.capabilities = capabilities;
            }

            const bool builds_checkout_editor = std::ranges::any_of(checkout_actions, [](const auto &action) {
                return action.name == unreal_requirements::unreal_editor;
            });
            auto unreal =
                resolve_unreal_environment(engine, scoped, catalog, source_engine, builds_checkout_editor);
            dotnet_scope = unreal.dotnet_scope;
            if (unreal.distribution == UnrealDistribution::Source)
            {
                evidence.recipe_version = unreal.recipe_version;
            }

            resolution = std::move(unreal.requirements);
        }
        catch (const std::exception &error)
        {
            if (!preview)
            {
                throw;
            }

            evidence.unresolved_recipe = error.what();
        }
    }

    const auto root = worker_dependency_root();
    const auto source_probe_scope = o.managed_setup_only && provisioning::has_machine_install_authority()
                                        ? UnrealSourceProbeScope::MachineHandoff
                                        : UnrealSourceProbeScope::Worker;
    const bool isolated_ugs =
        std::ranges::any_of(selected.steps,
                            [](const auto &step) { return step.editor_bundle.has_value(); }) &&
        std::ranges::all_of(selected.steps, [&](const auto &step) {
            return step.required_capabilities.empty() || step.editor_bundle ||
                   ugs_build(selected.steps, static_cast<size_t>(&step - selected.steps.data()) + 1);
        });
    for (const auto &entry : require_resolved(resolution))
    {
        const auto &id = entry.first;
        const auto &requirement = entry.second;
        const auto from_engine = std::ranges::any_of(
            requirement.sources, [&](const auto &source) { return source.recipe == engine_default; });
        if (source_engine && from_engine && isolated_ugs && !unreal_source_machine_component(id))
        {
            // The UGS producer provisions checkout tools inside the isolated build copy.
            continue;
        }

        const auto observe = [&] {
            if (!from_engine)
            {
                return observe_custom_requirement(root, id);
            }

            if (source_engine)
            {
                return observe_unreal_source_requirement(*source_engine, id, requirement.versions,
                                                         source_probe_scope);
            }

            return observe_unreal_requirement(engine, id, requirement.versions, dotnet_scope);
        };
        auto scope = DependencyScope::Worker;
        std::optional<provisioning::MachineComponent> component;
        if (from_engine && source_engine)
        {
            component = unreal_source_machine_component(id);
            scope = component ? DependencyScope::Machine : DependencyScope::Checkout;
        }

        evidence.requirements.push_back(
            {id, environment::inspect(requirement.versions, observe()), from_engine, component, scope});
    }

    return evidence;
}

provisioning::Preview find_preparation(const DependencyInspection &dependency,
                                       OperatorProfile &operator_profile)
{
    if (dependency.from_engine || !dependency.inspection.required.minimum() ||
        dependency.inspection.required.minimum() != dependency.inspection.required.maximum())
    {
        return provisioning::Unavailable{provisioning::Failure::Unavailable,
                                         "No supported preparation for this requirement"};
    }

    const auto *profile = operator_profile.get();
    const provisioning::Grants no_grants;
    return provisioning::preview(dependency.id, dependency.inspection.required, worker_dependency_root(),
                                 profile ? profile->preparation : no_grants);
}

constexpr auto unsatisfied_dependencies = 3;
constexpr auto restart_required_exit = 4;

bool environment_unready(const EnvironmentPlan &environment)
{
    return environment.status == EnvironmentPlanStatus::Blocked ||
           environment.status == EnvironmentPlanStatus::Unknown;
}

int doctor_workflow(const ResolvedPlan &plan, const Destinations &destinations, bool json,
                    const UnrealEngineLifecycle *engine, const source_control::Snapshot *source)
{
    const auto &environment = plan.environment();
    const auto status = environment_unready(environment) ? unsatisfied_dependencies : 0;
    if (json)
    {
        print_plan(plan, destinations, true, engine, source);
        return status;
    }

    if (engine)
    {
        print_engine_lifecycle(*engine, false);
    }

    if (source)
    {
        print_project_source(*source, false);
    }

    if (has_qualified_build(plan.steps()))
    {
        std::cout << "host " << host_target_name(plan.host()) << '\n';
        for (const auto &step : plan.steps())
        {
            if (step.build)
            {
                std::cout << operation_name(step.operation);
                print_build(*step.build, false);
                std::cout << '\n';
            }
        }
    }

    if (environment.recipe_version)
    {
        print_environment(environment, false);
        if (!environment.engine_setup.empty() || !environment.machine_installs.empty())
        {
            print_setup(environment, false);
        }

        return status;
    }

    if (!environment.reason.empty())
    {
        std::cout << environment.reason << '\n';
    }
    else if (environment.requirements.empty() && environment.engine_setup.empty())
    {
        std::cout << "No dependency requirements\n";
    }

    if (!environment.engine_setup.empty())
    {
        std::cout << "Source engine preparation available during setup\n";
        print_setup(environment, false);
    }

    for (const auto &entry : environment.requirements)
    {
        const auto &dependency = entry.dependency;
        const auto state = dependency.inspection.state;
        print_dependency(dependency);
        if (!dependency.from_engine && state == environment::InspectionState::incompatible)
        {
            std::cout << ". Use the required dependency version in " << dependency_root_variable;
        }

        std::cout << '\n';
    }

    return status;
}

#ifdef _WIN32
std::atomic_bool run_cancelled{false};

BOOL WINAPI cancel_run(DWORD event)
{
    if (event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT)
    {
        run_cancelled.store(true, std::memory_order_relaxed);
        return TRUE;
    }

    return FALSE;
}

bool cancellation_requested()
{
    return run_cancelled.load(std::memory_order_relaxed);
}

void watch_cancellation()
{
    if (!SetConsoleCtrlHandler(cancel_run, TRUE))
    {
        throw std::runtime_error("Could not enable run cancellation");
    }
}
#else
volatile std::sig_atomic_t run_cancelled = 0;

void cancel_run(int)
{
    run_cancelled = 1;
}

bool cancellation_requested()
{
    return run_cancelled != 0;
}

void watch_cancellation()
{
    if (std::signal(SIGINT, cancel_run) == SIG_ERR || std::signal(SIGTERM, cancel_run) == SIG_ERR)
    {
        throw std::runtime_error("Could not enable run cancellation");
    }
}
#endif

void stop_if_cancelled()
{
    if (cancellation_requested())
    {
        throw std::runtime_error("Run cancelled");
    }
}

struct PreparationRecord
{
    const provisioning::Action *action;
    std::variant<provisioning::Outcome, provisioning::Unavailable> result;
};

struct EnvironmentRunReport
{
    std::vector<PreparationRecord> preparation;
    EnvironmentInspection verification;
};

std::string_view preparation_failure_name(provisioning::Failure failure)
{
    switch (failure)
    {
    case provisioning::Failure::Denied:
        return "denied";
    case provisioning::Failure::Unavailable:
        return "unavailable";
    case provisioning::Failure::Conflict:
        return "conflict";
    case provisioning::Failure::Integrity:
        return "integrity";
    case provisioning::Failure::Cancelled:
        return "cancelled";
    }

    throw std::logic_error("Unknown preparation failure");
}

void write_environment_report(const fs::path &out, const EnvironmentPlan &plan,
                              const EnvironmentRunReport &report, std::string_view error = {})
{
    using artifacts::json_string;

    const auto path = out / environment_report_filename;
    std::ofstream stream(path, std::ios::binary);
    const auto status = error.empty() ? "verified" : cancellation_requested() ? "cancelled" : "failed";
    stream << "{\"recipe\":" << json_string(plan.recipe) << ",\"status\":" << json_string(status);
    if (!error.empty())
    {
        stream << ",\"reason\":" << json_string(error);
    }

    stream << ",\"preparation\":[";
    std::string_view separator;
    for (const auto &[action, result] : report.preparation)
    {
        stream << separator << "{\"kind\":" << json_string(environment::kind_name(action->id.kind))
               << ",\"name\":" << json_string(action->id.name)
               << ",\"action\":" << json_string(provisioning::action_name(action->provider))
               << ",\"version\":" << json_string(environment::version_text(action->version));
        if (const auto *outcome = std::get_if<provisioning::Outcome>(&result))
        {
            stream << ",\"outcome\":"
                   << json_string(*outcome == provisioning::Outcome::Installed ? "installed" : "reused");
        }
        else
        {
            const auto &failure = std::get<provisioning::Unavailable>(result);
            stream << ",\"outcome\":\"failed\",\"failure\":"
                   << json_string(preparation_failure_name(failure.failure))
                   << ",\"reason\":" << json_string(failure.reason);
        }

        stream << '}';
        separator = ",";
    }

    stream << ']';
    if (!plan.engine_setup.empty() && fs::is_directory(out / source_setup_directory))
    {
        stream << ",\"source_setup\":" << json_string(source_setup_directory);
    }

    stream << ",\"requirements\":[";
    separator = "";
    for (const auto &dependency : report.verification.requirements)
    {
        const auto &id = dependency.id;
        const auto &inspection = dependency.inspection;
        stream << separator << "{\"kind\":" << json_string(environment::kind_name(id.kind))
               << ",\"name\":" << json_string(id.name)
               << ",\"required_version\":" << json_string(environment::version_text(inspection.required))
               << ",\"inspection\":" << json_string(environment::state_name(inspection.state))
               << ",\"detail\":" << json_string(inspection.detected.detail);
        if (inspection.detected.version)
        {
            stream << ",\"detected_version\":"
                   << json_string(environment::version_text(*inspection.detected.version));
        }

        stream << '}';
        separator = ",";
    }

    stream << "]}\n";
    stream.close();
    if (!stream)
    {
        throw std::runtime_error("Could not write " + path_utf8(path));
    }
}

void prepare_environment(const EnvironmentPlan &plan, const OperatorProfile &profile,
                         EnvironmentRunReport &report)
{
    for (const auto &action : plan.actions)
    {
        stop_if_cancelled();
        try
        {
            // Reload operator policy for every action, independently of the plan.
            const auto current = profile.current();
            const provisioning::Grants no_grants;
            const auto outcome =
                provisioning::prepare(action, worker_dependency_root(),
                                      current ? current->preparation : no_grants, cancellation_requested);
            report.preparation.push_back({&action, outcome});
        }
        catch (const provisioning::Error &error)
        {
            report.preparation.push_back({&action, provisioning::Unavailable{error.failure, error.what()}});
            throw;
        }
        catch (const std::exception &error)
        {
            report.preparation.push_back(
                {&action, provisioning::Unavailable{provisioning::Failure::Unavailable, error.what()}});
            throw;
        }
    }
}

std::string activation_name(const environment::RequirementId &id)
{
    auto name = id.name;
    for (auto &c : name)
    {
        if (c >= 'a' && c <= 'z')
        {
            c = static_cast<char>(c - 'a' + 'A');
        }
    }

    return (id.kind == environment::RequirementKind::tool ? tool_variable_prefix : sdk_variable_prefix) +
           name;
}

void activate_environment(const EnvironmentPlan &plan, const EnvironmentInspection &verified,
                          UnrealProcessContext &process, bool checkout_pending = false)
{
    if (!verified.unresolved_recipe.empty())
    {
        throw std::runtime_error(verified.unresolved_recipe);
    }

    if (!std::ranges::equal(plan.requirements, verified.requirements,
                            [](const PlannedDependency &old, const DependencyInspection &current) {
                                return old.dependency.id == current.id &&
                                       old.dependency.from_engine == current.from_engine &&
                                       old.dependency.inspection.required == current.inspection.required;
                            }))
    {
        throw std::runtime_error("The selected environment changed during the run");
    }

    const auto root = worker_dependency_root();
    for (size_t index = 0; index < verified.requirements.size(); ++index)
    {
        const auto &dependency = verified.requirements[index];
        const auto &id = dependency.id;
        const auto &inspection = dependency.inspection;
        if (checkout_pending && dependency.scope == DependencyScope::Checkout &&
            plan.requirements[index].disposition == DependencyDisposition::Preparable &&
            inspection.state == environment::InspectionState::missing)
        {
            continue;
        }

        if (inspection.state != environment::InspectionState::satisfied)
        {
            throw std::runtime_error("Could not verify " + std::string(environment::kind_name(id.kind)) +
                                     " " + id.name + ": " + inspection.detected.detail);
        }

        if (!dependency.from_engine)
        {
            auto installation = dependency_installation(root, id);
            if (id.kind == environment::RequirementKind::tool)
            {
                installation /= custom_tool_executable;
            }

            process.environment.emplace(activation_name(id), std::move(installation));
        }
    }
}

EngineAdapter workflow_adapter(const Options &o, const Definition &file, HostTarget target)
{
    const auto pipeline = file.pipelines.find(o.name);
    if (file.engine.provider == unreal_provider && pipeline != file.pipelines.end() &&
        std::ranges::any_of(pipeline->second.steps,
                            [](const auto &step) { return step.package.scenes.has_value(); }))
    {
        const auto root = engine_root(o);
        if (!root.empty())
        {
            return unreal_package_adapter(fs::absolute(root), target);
        }
    }

    return unreal_adapter;
}

void revalidate_capabilities(const ResolvedPlan &plan, const EngineAdapter &adapter)
{
    for (const auto &step : plan.steps())
    {
        for (const auto capability : step.required_capabilities)
        {
            if (std::ranges::find(adapter.capabilities, capability) == adapter.capabilities.end())
            {
                throw std::runtime_error("Engine capability is no longer available: " +
                                         std::string(capability_name(capability)));
            }
        }
    }
}

std::string_view machine_outcome_name(provisioning::MachineInstallOutcome outcome)
{
    using enum provisioning::MachineInstallOutcome;
    switch (outcome)
    {
    case Installed:
        return "installed";
    case Reused:
        return "reused";
    case RestartRequired:
        return "restart_required";
    case Failed:
        return "failed";
    case Cancelled:
        return "cancelled";
    case Interrupted:
        return "interrupted";
    }

    throw std::logic_error("Unknown managed machine installation outcome");
}

std::string_view machine_recovery_name(provisioning::MachineRecoveryState state)
{
    using enum provisioning::MachineRecoveryState;
    switch (state)
    {
    case Installing:
        return "installing_or_interrupted";
    case Partial:
        return "partial";
    case CancelledInstall:
        return "cancelled";
    case Restart:
        return "restart_pending";
    }

    throw std::logic_error("Unknown managed machine recovery state");
}

int machine_exit(provisioning::MachineInstallOutcome outcome)
{
    using enum provisioning::MachineInstallOutcome;
    switch (outcome)
    {
    case Installed:
    case Reused:
        return 0;
    case RestartRequired:
        return restart_required_exit;
    default:
        return unsatisfied_dependencies;
    }
}

void print_machine_result(const provisioning::MachineInstallResult &result)
{
    using artifacts::json_string;
    std::cout << ",\"outcome\":" << json_string(machine_outcome_name(result.outcome));
    if (result.recovery)
    {
        std::cout << ",\"recovery_state\":" << json_string(machine_recovery_name(*result.recovery));
    }

    if (result.exit_code)
    {
        std::cout << ",\"exit_code\":" << *result.exit_code;
    }

    if (!result.reason.empty())
    {
        std::cout << ",\"reason\":" << json_string(result.reason);
    }

    if (result.verified)
    {
        if (result.verified->version)
        {
            std::cout << ",\"observed_version\":"
                      << json_string(environment::version_text(*result.verified->version));
        }

        std::cout << ",\"observation\":" << json_string(result.verified->detail);
    }

    if (!result.diagnostics.empty())
    {
        std::cout << ",\"diagnostics\":" << json_string(result.diagnostics);
    }

    std::cout << "}\n";
}

int report_machine_blocker(const provisioning::MachineInstallResult &result)
{
    std::cout << "{\"action\":\"managed_machine_recovery\",\"scope\":\"machine\"";
    print_machine_result(result);
    return machine_exit(result.outcome);
}

struct MachineRecoveryBlocked : std::runtime_error
{
    explicit MachineRecoveryBlocked(provisioning::MachineInstallResult evidence)
        : std::runtime_error(evidence.reason), result(std::move(evidence))
    {
    }

    provisioning::MachineInstallResult result;
};

void require_machine_recovery_clear()
{
    if (auto blocker = provisioning::machine_recovery_blocker())
    {
        throw MachineRecoveryBlocked(std::move(*blocker));
    }
}

EnvironmentInspection inspect_source_handoff(const Options &o, const Definition &file,
                                             const ResolvedPlan &plan, const UnrealEngineLifecycle &engine)
{
    const auto &environment = plan.environment();
    auto inspection = inspect_workflow_environment(o, file, plan.environment_selection(), true, false,
                                                   &engine, environment.engine_setup);
    if (!inspection.unresolved_recipe.empty())
    {
        throw std::runtime_error(inspection.unresolved_recipe);
    }

    if (inspection.recipe_version != environment.recipe_version)
    {
        throw std::runtime_error("The Unreal source recipe changed. Rerun doctor");
    }

    return inspection;
}

void verify_source_machine(const EnvironmentInspection &inspection)
{
    for (const auto &dependency : inspection.requirements)
    {
        if (dependency.scope == DependencyScope::Machine &&
            dependency.inspection.state != environment::InspectionState::satisfied)
        {
            throw std::runtime_error("Could not verify " + dependency.id.name + ": " +
                                     dependency.inspection.detected.detail);
        }
    }
}

int run_machine_setup(const Options &o, const Definition &file, const ResolvedPlan &plan,
                      const OperatorProfile &profile, const UnrealEngineLifecycle *source)
{
    const auto &environment = plan.environment();
    if (!plan.environment_selection().setup || !environment.recipe_version || !source)
    {
        std::cout << "Managed machine setup requires a selected source workflow with a leading setup step.\n";
        return unsatisfied_dependencies;
    }

    const auto inspect = [&] {
        return inspect_source_handoff(o, file, plan, reinspect_unreal_source(*source, plan.host()));
    };
    if (!provisioning::has_machine_install_authority())
    {
        require_machine_recovery_clear();
        if (environment.machine_installs.empty() && !environment_unready(environment))
        {
            verify_source_machine(inspect());
            std::cout << "Managed machine prerequisites are already satisfied.\n";
            return 0;
        }

        if (environment_unready(environment))
        {
            print_environment(environment, false);
        }

        std::cout << "Managed machine installation requires an already elevated administrator worker. "
                     "Use --managed-setup-only on the authorized worker.\n";
        return unsatisfied_dependencies;
    }

    if (!o.managed_setup_only)
    {
        require_machine_recovery_clear();
        std::cout << "Use --managed-setup-only to isolate the administrator phase from project execution.\n";
        return unsatisfied_dependencies;
    }

    watch_cancellation();
    int status = 0;
    const auto work = [&](const provisioning::MachineInstall &install) {
        if (environment_unready(environment))
        {
            print_environment(environment, false);
            status = unsatisfied_dependencies;
            return false;
        }

        // A blocked or newly missing prerequisite invalidates the original plan before any installer runs.
        const auto fresh = inspect();
        for (const auto &dependency : fresh.requirements)
        {
            using enum environment::InspectionState;
            if (!dependency.machine_component || dependency.inspection.state == satisfied)
            {
                continue;
            }

            if (dependency.inspection.state != missing ||
                std::ranges::none_of(environment.machine_installs, [&](const auto &action) {
                    return action.install.scope.component == *dependency.machine_component;
                }))
            {
                throw std::runtime_error("The machine prerequisite " + dependency.id.name +
                                         " changed. Rerun doctor. " + dependency.inspection.detected.detail);
            }
        }

        std::vector<const provisioning::MachineInstallRecipe *> completed_installers;
        for (const auto &action : environment.machine_installs)
        {
            const auto component = action.install.scope.component;
            const auto probe = [&](std::optional<environment::Version> exact) {
                const auto current = reinspect_unreal_source(*source, plan.host());
                const auto inspected = inspect_source_handoff(o, file, plan, current);
                const auto found = std::ranges::find_if(inspected.requirements, [&](const auto &dependency) {
                    return dependency.scope == DependencyScope::Machine &&
                           dependency.machine_component == component;
                });
                if (found == inspected.requirements.end())
                {
                    throw std::runtime_error(
                        "The source recipe or machine requirement changed. Rerun doctor");
                }

                if (exact)
                {
                    return environment::inspect(
                        found->inspection.required,
                        observe_unreal_source_requirement(current, found->id,
                                                          environment::VersionConstraint::exact(*exact),
                                                          UnrealSourceProbeScope::MachineHandoff));
                }

                return found->inspection;
            };
            const bool already_launched =
                std::ranges::any_of(completed_installers, [&](const auto *previous) {
                    return action.install.shares_installer_with(*previous);
                });
            const auto result =
                install(action, [&] { return profile.current_machine_install(); }, probe, already_launched);
            using artifacts::json_string;
            std::cout << "{\"action\":\"install_machine_prerequisite\",\"recipe\":"
                      << json_string(action.recipe)
                      << ",\"component\":" << json_string(provisioning::component_name(component))
                      << ",\"revision\":" << json_string(std::to_string(action.install.scope.revision))
                      << ",\"requested_version\":"
                      << json_string(environment::version_text(action.install.version))
                      << ",\"sha256\":" << json_string(action.install.payload.sha256);
            if (!action.install.layout_sha256.empty())
            {
                std::cout << ",\"layout_sha256\":" << json_string(action.install.layout_sha256);
            }

            print_machine_result(result);
            using enum provisioning::MachineInstallOutcome;
            status = machine_exit(result.outcome);
            if (status != 0)
            {
                return false;
            }

            if (result.outcome == Installed)
            {
                completed_installers.push_back(&action.install);
            }
        }

        const auto current = inspect();
        verify_source_machine(current);
        for (const auto &planned : environment.requirements)
        {
            if (planned.dependency.machine_component &&
                std::ranges::none_of(current.requirements, [&](const auto &dependency) {
                    return dependency.machine_component == planned.dependency.machine_component &&
                           dependency.inspection.required == planned.dependency.inspection.required;
                }))
            {
                throw std::runtime_error("The source machine requirements changed. Rerun doctor");
            }
        }

        return true;
    };

    std::vector<provisioning::MachineComponent> components;
    for (const auto &planned : environment.requirements)
    {
        if (planned.dependency.machine_component)
        {
            components.push_back(*planned.dependency.machine_component);
        }
    }

    if (const auto blocker =
            provisioning::run_machine_install_phase(components, work, cancellation_requested))
    {
        return report_machine_blocker(*blocker);
    }

    if (status == 0)
    {
        if (environment.machine_installs.empty())
        {
            std::cout << "Managed machine prerequisites are already satisfied.\n";
        }
        else
        {
            std::cout << "Managed prerequisites verified. Rerun from a standard worker without "
                         "--managed-setup-only.\n";
        }
    }

    return status;
}

#ifdef _WIN32
void record_perforce_publication(const PerforcePublication &effect, const artifacts::ZipExport &archive,
                                 const artifacts::ArchiveVersion &version, const fs::path &output)
{
    const auto receipt =
        source_control::publish_archive(effect.depot_path, archive, version, output, stop_if_cancelled);
    const auto pending = output / "receipt.pending";
    std::ofstream stream(pending, std::ios::binary);
    stream.exceptions(std::ios::badbit | std::ios::failbit);
    stream << receipt;
    stream.close();
    fs::rename(pending, output / artifacts::receipt_filename);
    std::cout << "publish -> " << (output / artifacts::receipt_filename) << '\n';
}
#endif

std::optional<std::string> public_environment(std::string_view name);

int run_ugs_application(const Options &o, const ResolvedPlan &plan)
{
#ifdef _WIN32
    if (o.managed_setup_only || provisioning::has_machine_install_authority() || !o.project.empty() ||
        o.out.empty())
    {
        throw std::invalid_argument(
            "Run the independent UGS workflow from a standard worker with --engine and fresh external --out");
    }

    const auto engine = require_engine_root(o);
    const auto output = fs::weakly_canonical(fs::absolute(o.out));
    if (artifacts::contains_physical_path(fs::canonical(engine), output) || fs::exists(output))
    {
        throw std::invalid_argument(
            "UGS application output must be fresh and outside the Perforce source root");
    }

    const auto steps = plan.steps();
    if (steps.size() == 2)
    {
        source_control::validate_archive_publication_grant(steps.back().perforce_publish->depot_path, output);
    }

    require_machine_recovery_clear();
    fs::create_directories(output.parent_path());
    if (!fs::create_directory(output))
    {
        throw std::runtime_error("UGS application run output is already in use");
    }

    watch_cancellation();
    const UnrealProcessContext process{{}, cancellation_requested};
    const auto resume_receipt = public_environment(ugs_resume_receipt);
    const auto resume_pin = public_environment(ugs_resume_sha256);
    if (resume_receipt.has_value() != resume_pin.has_value())
    {
        throw std::invalid_argument("Set both the UGS resume receipt and its independent SHA-256 pin");
    }

    const auto channel = *steps.front().ugs_update;
    const auto step_output = output / (step_directory_prefix + std::to_string(1));
    const auto [archive, version] =
        resume_receipt
            ? unreal_detail::resume_ugs_application(engine, channel, step_output, from_utf8(*resume_receipt),
                                                    *resume_pin, stop_if_cancelled)
            : unreal_detail::build_ugs_application(engine, channel, step_output, process, stop_if_cancelled);
    std::cout << "ugs_update -> " << archive.path << '\n';
    if (steps.size() == 2)
    {
        record_perforce_publication(*steps.back().perforce_publish, archive, version,
                                    output / (step_directory_prefix + std::to_string(2)));
    }

    return 0;
#else
    (void)o;
    (void)plan;
    throw std::runtime_error("UGS application updates require Windows x64");
#endif
}

int run(const Options &o, const Definition &file, const ResolvedPlan &plan, const Destinations &destinations,
        const OperatorProfile &operator_profile, const UnrealEngineLifecycle *source_engine)
{
    const auto &environment = plan.environment();
    if (environment_unready(environment))
    {
        print_environment(environment, false);
        std::cerr << "The workflow environment is not ready for execution\n";
        return unsatisfied_dependencies;
    }

#if !defined(_WIN32) || !defined(_M_X64)
    if (!environment.actions.empty())
    {
        print_environment(environment, false);
        std::cout << "Preparing dependencies requires Windows x64\n";
        return unsatisfied_dependencies;
    }
#endif

    std::optional<InstalledUnreal> installed;
    const auto steps = plan.steps();
    const bool has_engine_steps = std::ranges::any_of(steps, [&](const auto &step) {
        return !step.required_capabilities.empty() && !step.editor_bundle &&
               !ugs_build(steps, static_cast<size_t>(&step - steps.data()) + 1);
    });
    const bool isolated_ugs = !has_engine_steps && std::ranges::any_of(steps, [](const auto &step) {
        return step.editor_bundle.has_value();
    });
    if (has_engine_steps)
    {
        if (environment.engine_setup.empty())
        {
            installed = locate_unreal(o, plan.engine(), plan.host(), plan.steps());
        }
        else
        {
            const auto project = unreal_project(o, plan.engine());
            if (project.extension() != unreal_project_extension || !fs::is_regular_file(project))
            {
                throw std::runtime_error("Missing Unreal project: " + path_utf8(project));
            }
        }
    }

    const auto id = std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    const bool perforce_package = std::ranges::any_of(
        plan.steps(), [](const auto &step) { return step.package.perforce_source.has_value(); });
    const auto default_parent = perforce_package ? fs::temp_directory_path() : o.file.parent_path();
    const auto out =
        fs::absolute(o.out.empty() ? default_parent / state_directory / run_directory / id : o.out);
    if (perforce_package &&
        artifacts::contains_physical_path(
            fs::weakly_canonical(unreal_project(o, plan.engine()).parent_path()), fs::weakly_canonical(out)))
    {
        throw std::invalid_argument("Use a run output directory outside the verified Perforce project scope");
    }

    if (installed &&
        std::ranges::any_of(plan.steps(), [](const auto &step) { return !step.package.scenes.empty(); }))
    {
        dh::validate_unreal_package_output(installed->project, out);
    }

    const auto resolved_out = fs::weakly_canonical(out);
    const auto dependency_root = worker_dependency_root();
    const auto overlaps_worker_files = [&](const fs::path &path) {
        const auto overlaps = [&](const fs::path &protected_path) {
            return artifacts::contains_physical_path(path, protected_path) ||
                   artifacts::contains_physical_path(protected_path, path);
        };
        return (std::ranges::any_of(environment.requirements,
                                    [](const auto &row) { return !row.dependency.from_engine; }) &&
                overlaps(fs::weakly_canonical(dependency_root))) ||
               std::ranges::any_of(environment.actions,
                                   [&](const auto &action) { return overlaps(action.source); });
    };
    if (overlaps_worker_files(resolved_out))
    {
        throw std::invalid_argument("Run output overlaps operator dependency files");
    }

    const auto validate_directory_store = [&](const fs::path &store, const fs::path &project) {
        if (artifacts::contains_physical_path(store, resolved_out) ||
            artifacts::contains_physical_path(resolved_out, store) ||
            artifacts::contains_physical_path(store, fs::canonical(project)) || overlaps_worker_files(store))
        {
            throw std::invalid_argument("Artifact store overlaps the run output, Unreal project or "
                                        "operator dependency files");
        }

        dh::validate_unreal_package_output(project, store);
    };

    std::map<std::string, fs::path, std::less<>> resolved_publication_paths;
    std::map<size_t, std::optional<dh::artifacts::VerifiedProduct>> publication_products;
    std::map<size_t, artifacts::ZipExport> publication_exports;
    for (const auto &step : plan.steps())
    {
        if (step.perforce_publish)
        {
            source_control::validate_archive_publication_grant(step.perforce_publish->depot_path, out);
        }

        if (step.publish)
        {
            if (!installed)
            {
                throw std::logic_error("Publication requires an installed engine");
            }

            if (step.publish->http)
            {
                if (step.publish->credential && !destinations.defer_destination_access)
                {
                    const auto ordinal = static_cast<size_t>(&step - plan.steps().data()) + 1;
                    const auto invocation = secret_invocation(operator_profile, o.file, plan.workflow(),
                                                              ordinal, *step.publish->credential);
                    if (invocation.grant.consumer != http_secret_consumer)
                    {
                        throw std::invalid_argument(secret_denied);
                    }
                }

                publication_products.try_emplace(step.publish->package_step);
                continue;
            }

            const auto &store = destinations.directories.at(step.publish->request.store);
            const auto &project = installed->project;
            if (step.publish->credential)
            {
#ifdef _WIN32
                if (!fixed_local_path(resolved_out) || !fixed_local_path(fs::canonical(project)) ||
                    !fixed_local_path(fs::canonical(o.file)))
                {
                    throw std::invalid_argument(
                        "Explicit SMB publication requires local project and scratch paths");
                }

                if (!destinations.defer_destination_access)
                {
                    const auto ordinal = static_cast<size_t>(&step - plan.steps().data()) + 1;
                    secret_invocation(operator_profile, o.file, plan.workflow(), ordinal,
                                      *step.publish->credential);
                }
#else
                throw std::invalid_argument("Explicit SMB credentials require Windows");
#endif
            }
            else if (!destinations.deferred_directory_roots.contains(step.publish->request.store))
            {
                validate_directory_store(store, project);
            }

            publication_products.try_emplace(step.publish->package_step);
        }
    }

    const auto inspect_source = [&] {
        require_machine_recovery_clear();
        // The isolated producer revalidates its source itself. This check refreshes the machine requirements.
        return inspect_source_handoff(o, file, plan,
                                      isolated_ugs ? *source_engine
                                                   : reinspect_unreal_source(*source_engine, plan.host()));
    };
    stop_if_cancelled();
    if (source_engine && environment.recipe_version)
    {
        verify_source_machine(inspect_source());
    }

    fs::create_directories(out.parent_path());
    if (!fs::create_directory(out))
    {
        throw std::runtime_error("Output directory already exists: " + out.string());
    }

    UnrealProcessContext process{{}, cancellation_requested};
    std::map<size_t, artifacts::VerifiedProduct> editor_builds;
#ifdef _WIN32
    std::map<size_t, std::pair<artifacts::ZipExport, artifacts::ArchiveVersion>> editor_archives;
    const auto resume_receipt = public_environment(ugs_resume_receipt);
    const auto resume_pin = public_environment(ugs_resume_sha256);
    if (resume_receipt.has_value() != resume_pin.has_value())
    {
        throw std::invalid_argument("Set both the UGS resume receipt and its independent SHA-256 pin");
    }
#endif
    const auto qualify_step = [&](const ResolvedStep &step) {
        if (step.build && step.build->target &&
            !ugs_build(plan.steps(), static_cast<size_t>(&step - plan.steps().data()) + 1))
        {
            const auto qualify =
                unreal_build_target_resolver(installed->tools.root, installed->project, plan.host());
            if (qualify(step.build->specification, step.package) != *step.build->target)
            {
                throw std::runtime_error("The qualified Unreal target changed during the run");
            }
        }
    };
    const auto perform = [&](const ResolvedStep &step, size_t index) {
        stop_if_cancelled();
        if (source_engine)
        {
            require_machine_recovery_clear();
        }

        const auto name = dh::operation_name(step.operation);
        if (step.secret)
        {
            return consume_secret(operator_profile, o.file, plan.workflow(), index, *step.secret, process);
        }

        auto product = out / (step_directory_prefix + std::to_string(index));
#ifdef _WIN32
        if (const auto *bundle = ugs_build(plan.steps(), index))
        {
            if (resume_receipt)
            {
                std::cout << name << " -> verify retained UGS Editor bundle" << std::endl;
                return 0;
            }

            std::cout << name << " -> " << product << std::endl;
            editor_builds.emplace(index, unreal_detail::build_ugs_editor(
                                             require_engine_root(o), unreal_project(o, plan.engine()),
                                             *step.build, *bundle, product, process, stop_if_cancelled));
            return 0;
        }

        if (const auto &bundle = step.editor_bundle)
        {
            if (resume_receipt)
            {
                const auto &build = plan.steps()[bundle->build_step - 1].build;
                auto reused = unreal_detail::resume_ugs_editor(
                    require_engine_root(o), unreal_project(o, plan.engine()), *build, *bundle, product,
                    from_utf8(*resume_receipt), *resume_pin, stop_if_cancelled);
                std::cout << name << " -> " << reused.first.path << std::endl;
                editor_archives.emplace(index, std::move(reused));
                return 0;
            }

            if (!bundle->source ||
                source_control::inspect_ugs_source(unreal_project(o, plan.engine()),
                                                   require_engine_root(o)) != *bundle->source)
            {
                throw std::runtime_error("UGS source changed after the editor build");
            }

            const auto &verified = editor_builds.at(bundle->build_step);
            const auto archive =
                artifacts::export_zip(verified, product / artifacts::zip_export_directory, stop_if_cancelled);
            std::ofstream receipt(product / "editor-bundle.json", std::ios::binary);
            receipt.exceptions(std::ios::badbit | std::ios::failbit);
            receipt << artifacts::editor_bundle_receipt(verified, archive);
            receipt.close();
            if (std::ranges::any_of(plan.steps(), [&](const auto &consumer) {
                    return consumer.perforce_publish && consumer.perforce_publish->producer_step == index;
                }))
            {
                editor_archives.emplace(
                    index, std::pair(archive, artifacts::editor_archive_version({verified, archive},
                                                                                stop_if_cancelled)));
            }

            std::cout << name << " -> " << archive.path << std::endl;
            return 0;
        }

        if (step.perforce_publish)
        {
            const auto &effect = *step.perforce_publish;
            const auto &[archive, version] = editor_archives.at(effect.producer_step);
            record_perforce_publication(effect, archive, version, product);
            return 0;
        }
#endif

        if (step.publish)
        {
            OperatorProfile current(std::getenv(profile_environment));
            if (publication_destinations(o.file, file, current, &plan, true) != destinations)
            {
                throw std::runtime_error("The operator publication destination changed during the run");
            }

            stop_if_cancelled();
            const auto &effect = *step.publish;
            const auto &verified = publication_products.at(effect.package_step);
            if (!verified)
            {
                throw std::logic_error("Publish did not receive a verified package product");
            }

            verified->verify_content_report(stop_if_cancelled);
            const artifacts::ZipExport *archive = nullptr;
            if (effect.request.archive)
            {
                auto found = publication_exports.find(effect.package_step);
                if (found == publication_exports.end())
                {
                    const auto exports = out / (step_directory_prefix + std::to_string(effect.package_step)) /
                                         artifacts::zip_export_directory;
                    found = publication_exports
                                .emplace(effect.package_step,
                                         artifacts::export_zip(*verified, exports, stop_if_cancelled))
                                .first;
                }

                archive = &found->second;
            }

            if (effect.http)
            {
                const auto &http = file.stores.at(effect.request.store).http.value();
                const auto &grant = destinations.http.at(effect.request.store);
#ifdef _WIN32
                if (destinations.defer_destination_access)
                {
                    const auto root = from_utf8(grant.receipt_root);
                    const auto base = o.file.parent_path();
                    if (!fixed_local_path(root) || !fs::is_directory(root) ||
                        artifacts::contains_physical_path(base, root) ||
                        artifacts::contains_physical_path(root, base))
                    {
                        throw std::invalid_argument(
                            "HTTP publication requires an existing operator receiptRoot");
                    }
                }
#endif
                artifacts::HttpProvider::Bearer bearer;
#ifdef _WIN32
                if (effect.credential)
                {
                    bearer = [&](const auto &use) {
                        const auto invocation =
                            secret_invocation(current, o.file, plan.workflow(), index, *effect.credential);
                        if (invocation.grant.consumer != http_secret_consumer)
                        {
                            throw std::invalid_argument(secret_denied);
                        }

                        PrivateCredentialResponse response;
                        private_credential(invocation, effect.credential->provider, "--http", response,
                                           process);
                        use(std::wstring_view(response.value.data()));
                    };
                }
#endif
                artifacts::HttpProvider provider({http.options, from_utf8(grant.receipt_root),
                                                  http_metadata(http.body, verified->manifest()),
                                                  grant.idempotency},
                                                 *archive, std::move(bearer));
                const auto receipt =
                    artifacts::publish_verified(provider, effect.request, *verified, stop_if_cancelled);
                std::cout << name << " -> " << from_utf8(receipt.location.reference).make_preferred()
                          << std::endl;
                return 0;
            }

            const auto publish = [&](const fs::path &destination) {
                artifacts::DirectoryProvider provider(destination, archive);
                return artifacts::publish_verified(provider, effect.request, *verified, stop_if_cancelled);
            };
            const auto receipt = [&] {
                if (!effect.credential)
                {
                    const auto &store = effect.request.store;
                    const auto deferred = destinations.deferred_directory_roots.find(store);
                    if (deferred == destinations.deferred_directory_roots.end())
                    {
                        return publish(destinations.directories.at(store));
                    }

                    const auto base = o.file.parent_path();
                    const auto destination = artifacts::resolve_destination(base, deferred->second,
                                                                            file.stores.at(store).path.value);
                    if (artifacts::contains_physical_path(destination, base) ||
                        artifacts::contains_physical_path(base / ".git", destination) ||
                        artifacts::contains_physical_path(base / state_directory, destination))
                    {
                        throw std::invalid_argument(
                            "Artifact store overlaps the definition or reserved state: " + store);
                    }

                    for (const auto &[other, path] : resolved_publication_paths)
                    {
                        if (other != store && (artifacts::contains_physical_path(destination, path) ||
                                               artifacts::contains_physical_path(path, destination)))
                        {
                            throw std::invalid_argument("Overlapping artifact stores: " + other + " and " +
                                                        store);
                        }
                    }

                    validate_directory_store(destination, installed->project);
                    const auto [known, inserted] = resolved_publication_paths.emplace(store, destination);
                    if (!inserted && known->second != destination)
                    {
                        throw std::runtime_error("The resolved artifact store changed during the run: " +
                                                 store);
                    }

                    return publish(destination);
                }

#ifdef _WIN32
                const auto root = from_utf8(current.get()->allowed_roots.at(effect.request.store));
                const auto &store = file.stores.at(effect.request.store);
                const auto project = fs::canonical(installed->project);
                const auto checkout = fs::canonical(o.file).parent_path();
                const auto git = fs::weakly_canonical(checkout / ".git");
                const auto worker_state = fs::weakly_canonical(checkout / state_directory);
                const auto logon =
                    logon_smb(current, o.file, plan.workflow(), index, *effect.credential, process);
                const auto destination =
                    artifacts::resolve_destination(o.file.parent_path(), root, store.path.value);
                if (artifacts::contains_physical_path(destination, resolved_out) ||
                    artifacts::contains_physical_path(resolved_out, destination) ||
                    artifacts::contains_physical_path(destination, project) ||
                    (fixed_local_path(git) && artifacts::contains_physical_path(git, destination)) ||
                    (fixed_local_path(worker_state) &&
                     artifacts::contains_physical_path(worker_state, destination)))
                {
                    throw std::invalid_argument(
                        "SMB destination aliases the run output, project or reserved state");
                }

                dh::validate_unreal_package_output(project, destination);
                return publish(destination);
#else
                throw std::invalid_argument("Explicit SMB credentials require Windows");
#endif
            }();
            if (receipt.location.export_cleanup_pending)
            {
                std::cerr << "Archive committed; disposable ZIP cleanup is pending: " << archive->path
                          << '\n';
            }
            else if (effect.request.archive &&
                     effect.request.archive->transfer == artifacts::DirectoryTransfer::Move)
            {
                publication_exports.erase(effect.package_step);
            }

            std::cout << name << " -> " << from_utf8(receipt.location.reference).make_preferred()
                      << std::endl;
            return 0;
        }

        if (environment.recipe_version)
        {
            activate_environment(environment, inspect_source(), process);
            revalidate_capabilities(plan, workflow_adapter(o, file, plan.host()));
            installed = locate_unreal(o, plan.engine(), plan.host(), plan.steps());
            qualify_step(step);
        }

        const auto &engine = installed.value();
        if (step.package.source_revision || step.package.perforce_source)
        {
            const auto current = inspect_unreal_project_source(engine.project);
            if (current.revision() != step.package.source_revision ||
                current.perforce != step.package.perforce_source)
            {
                throw std::runtime_error("Project source changed after planning the package");
            }

            if (current.perforce && step.package.strict.value_or(false) &&
                current.perforce->state != source_control::State::Verified)
            {
                throw std::runtime_error(current.perforce->diagnostic);
            }
        }

        const auto requested = publication_products.find(index);
        std::optional<artifacts::VerifiedProduct> archive_product;
        auto *verified = requested != publication_products.end() ? &requested->second
                         : step.package.archive                  ? &archive_product
                                                                 : nullptr;
        std::cout << name << " -> " << product << std::endl;
        if (dh::execute(engine.tools, step, plan.host(), engine.project, product, verified, process) != 0)
        {
            stop_if_cancelled();
            std::cerr << name << " failed\n";
            return 1;
        }

        if (step.package.archive)
        {
            if (!verified || !verified->has_value())
            {
                throw std::logic_error("ZIP export did not receive a verified package product");
            }

            const auto archive = artifacts::export_zip(**verified, product / artifacts::zip_export_directory,
                                                       stop_if_cancelled);
            std::cout << "{\"action\":\"export_zip\",\"package_step\":" << index
                      << ",\"path\":" << artifacts::json_string(path_utf8(archive.path))
                      << ",\"bytes\":" << archive.archive.bytes
                      << ",\"sha256\":" << artifacts::json_string(archive.archive.sha256)
                      << ",\"content_sha256\":" << artifacts::json_string(archive.content.sha256);
            if (archive.content_policy)
            {
                std::cout << ",\"content_policy\":"
                          << artifacts::content_qualification_json(*archive.content_policy);
            }

            std::cout << "}\n";
            if (requested != publication_products.end())
            {
                publication_exports.emplace(index, archive);
            }
        }

        return 0;
    };
    const auto verify = [&](const EnvironmentPlan &selected_plan) {
        EnvironmentRunReport report;
        try
        {
            stop_if_cancelled();
            const bool setup = plan.environment_selection().setup;
            if (selected_plan.recipe_version)
            {
                report.verification = inspect_source();
                verify_source_machine(report.verification);
            }

            prepare_environment(selected_plan, operator_profile, report);
            stop_if_cancelled();
            if (!selected_plan.recipe_version)
            {
                report.verification = inspect_workflow_environment(o, file, plan.environment_selection(),
                                                                   true, setup && source_engine != nullptr);
            }
            else
            {
                report.verification = inspect_source();
            }

            activate_environment(selected_plan, report.verification, process,
                                 !selected_plan.engine_setup.empty());
            if (source_engine && setup)
            {
                if (!selected_plan.engine_setup.empty())
                {
                    std::cout << "Preparing Unreal source engine tools -> " << out / source_setup_directory
                              << std::endl;
                }

                const auto verify_prerequisites = [&](const UnrealEngineLifecycle &current) {
                    require_machine_recovery_clear();
                    if (selected_plan.recipe_version)
                    {
                        report.verification = inspect_source_handoff(o, file, plan, current);
                        activate_environment(selected_plan, report.verification, process, true);
                    }
                };
                prepare_unreal_source(*source_engine, plan.host(), plan.steps(), selected_plan.engine_setup,
                                      out / source_setup_directory, process, verify_prerequisites);
                if (selected_plan.recipe_version)
                {
                    report.verification = inspect_source();
                    activate_environment(selected_plan, report.verification, process);
                }
            }

            if (has_engine_steps)
            {
                revalidate_capabilities(plan, workflow_adapter(o, file, plan.host()));
                installed = locate_unreal(o, plan.engine(), plan.host(), plan.steps());
                for (const auto &step : plan.steps())
                {
                    qualify_step(step);
                }
            }

            stop_if_cancelled();
        }
        catch (const std::exception &error)
        {
            write_environment_report(out, selected_plan, report, error.what());
            throw;
        }

        write_environment_report(out, selected_plan, report);
        std::cout << "Environment verified: " << out / environment_report_filename << '\n';
    };
    const auto status = execute_plan(plan, perform, verify);
    stop_if_cancelled();
    if (status != 0)
    {
        return status;
    }

    std::cout << "Succeeded: " << out << '\n';
    return 0;
}

std::optional<std::string> public_environment(std::string_view name)
{
#ifdef _WIN32
    const auto key = from_utf8(name).wstring();
    for (;;)
    {
        SetLastError(ERROR_SUCCESS);
        const auto size = GetEnvironmentVariableW(key.c_str(), nullptr, 0);
        if (size == 0)
        {
            const auto error = GetLastError();
            if (error == ERROR_ENVVAR_NOT_FOUND)
            {
                return {};
            }

            if (error == ERROR_SUCCESS)
            {
                return std::string{};
            }

            throw std::runtime_error("Cannot read public environment input");
        }

        std::wstring text(size, L'\0');
        SetLastError(ERROR_SUCCESS);
        const auto length = GetEnvironmentVariableW(key.c_str(), text.data(), size);
        if (length == 0)
        {
            const auto error = GetLastError();
            if (error == ERROR_ENVVAR_NOT_FOUND)
            {
                return {};
            }

            if (error != ERROR_SUCCESS)
            {
                throw std::runtime_error("Cannot read public environment input");
            }
        }

        if (length < size)
        {
            text.resize(length);
            return path_utf8(text);
        }
    }
#else
    if (const auto *text = std::getenv(std::string(name).c_str()))
    {
        return std::string(text);
    }

    return {};
#endif
}

std::string read_ugs_config(const fs::path &path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot open the UGS configuration");
    }

    input.exceptions(std::ios::badbit);
    std::ostringstream contents;
    contents << input.rdbuf();
    return contents.str();
}

void ugs_config(const Options &o)
{
    using namespace source_control;
    const auto existing = o.config.empty() ? std::string{} : read_ugs_config(o.config);
    const auto proposed =
        configure_ugs_archive(existing, o.depot_project, o.editor_archive,
                              o.modern ? UgsArchiveSyntax::Modern : UgsArchiveSyntax::Legacy);
    if (o.out.empty())
    {
#ifdef _WIN32
        if (_setmode(_fileno(stdout), _O_BINARY) == -1)
        {
            throw std::runtime_error("Cannot select binary output for the UGS configuration preview");
        }
#endif
        std::cout << proposed;
        return;
    }

    if (fs::is_regular_file(o.out) && read_ugs_config(o.out) == proposed)
    {
        return;
    }

    std::FILE *file = nullptr;
#ifdef _WIN32
    _wfopen_s(&file, o.out.c_str(), L"wbx");
#else
    file = std::fopen(o.out.c_str(), "wbx");
#endif
    if (!file)
    {
        throw std::runtime_error("Cannot create the proposed UGS configuration at a new path");
    }

    const auto written = std::fwrite(proposed.data(), 1, proposed.size(), file);
    const auto closed = std::fclose(file);
    if (written != proposed.size() || closed != 0)
    {
        throw std::runtime_error("Failed to write the proposed UGS configuration");
    }
}

int dispatch(const Options &o)
{
    if (o.command == Command::UgsConfig)
    {
        ugs_config(o);
        return 0;
    }

    if (o.command == Command::Init)
    {
        init(o);
        return 0;
    }

    if (o.command == Command::Unknown)
    {
        throw std::invalid_argument("Unknown command. Run " + std::string(executable_name) + " " +
                                    std::string(help_command.spelling));
    }

    std::ifstream stream(o.file, std::ios::binary);
    if (!stream)
    {
        throw std::runtime_error("Cannot open " + o.file.string());
    }

    std::ostringstream source;
    source << stream.rdbuf();
    auto inputs = o.inputs;
    inputs.environment = public_environment;
    inputs.structural = o.command == Command::Check;
    const auto file = dh::parse(source.str(), o.file, inputs);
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
                    throw std::invalid_argument(path_utf8(o.file) + ": " +
                                                at_source(asset.source, error.what()));
                }
            }
        }
    }

    const bool named_doctor = o.command == Command::Doctor && !o.name.empty();
    OperatorProfile operator_profile(std::getenv(profile_environment));
    constexpr auto host = dh::current_host_target();
    if (o.command == Command::Check || (o.command == Command::Doctor && !named_doctor))
    {
        dh::validate_bindings(file, host);
        if (o.command == Command::Check)
        {
            publication_destinations(o.file, file, operator_profile);
        }

        dh::resolve_adapter(adapters, file.engine.provider, file.engine.provider_source);
        if (o.command == Command::Check)
        {
            std::cout << "Definition valid\n";
            for (const auto &[name, pipeline] : file.pipelines)
            {
                size_t index = 0;
                for (const auto &step : pipeline.steps)
                {
                    ++index;
                    const auto &reference = step.package.content_policy;
                    if (!reference)
                    {
                        continue;
                    }

                    std::cout << name << " package step " << index << ": ";
                    if (const auto policy = dh::resolve_content_policy(file, reference))
                    {
                        print_content_policy(*policy, step.package.scenes.has_value(), false);
                    }
                    else
                    {
                        std::cout << "content_policy requires a runtime input";
                    }

                    std::cout << '\n';
                }
            }
        }
        else
        {
            const auto project = unreal_project(o, file.engine);
            if (project.extension() != unreal_project_extension || !fs::is_regular_file(project))
            {
                throw std::runtime_error("Missing Unreal project: " + project.string());
            }

            const auto engine = inspect_unreal_engine(require_engine_root(o), host);
            const auto project_source = inspect_unreal_project_source(project);
            std::cout << "Project " << project << '\n';
            print_engine_lifecycle(engine, false);
            if (project_source.perforce)
            {
                print_project_source(*project_source.perforce, false);
            }

            return engine.metadata_blocker.empty() && engine.package_blocker.empty()
                       ? 0
                       : unsatisfied_dependencies;
        }

        return 0;
    }

    if (o.command == Command::Run)
    {
        dh::require_content_policy_execution_supported(file, o.name);
    }

    const auto selected = file.pipelines.find(o.name);
    if (selected != file.pipelines.end() && !selected->second.steps.empty() &&
        selected->second.steps.front().ugs_update)
    {
        const auto plan = dh::plan(file, o.name, std::span(&unreal_adapter, 1), host, {});
        if (o.command == Command::Run)
        {
            return run_ugs_application(o, plan);
        }

        if (named_doctor)
        {
            return doctor_workflow(plan, {}, o.json, nullptr, nullptr);
        }

        print_plan(plan, {}, o.json, nullptr, nullptr);
        return 0;
    }

    const auto adapter = workflow_adapter(o, file, host);
    const auto project_source = inspect_unreal_project_source(unreal_project(o, file.engine));
    const auto *source_report = project_source.perforce ? &*project_source.perforce : nullptr;
    std::optional<UnrealEngineLifecycle> engine;
    const auto pipeline = file.pipelines.find(o.name);
    const bool ugs_requested =
        pipeline != file.pipelines.end() && std::ranges::any_of(pipeline->second.steps, [](const auto &step) {
            return step.operation == Operation::EditorBundle;
        });
    const bool source_setup_requested = supports_unreal_source_setup(host) &&
                                        pipeline != file.pipelines.end() && !pipeline->second.steps.empty() &&
                                        pipeline->second.steps.front().operation == Operation::Setup;
    // A preview can inspect target rules before the tools required to execute them exist.
    const auto recipe = pipeline == file.pipelines.end() ? engine_default_environment
                                                         : pipeline->second.selected_environment();
    const bool inspect_source_recipe = supports_unreal_source_setup(host) && !engine_root(o).empty();
    const auto source_recipe_engine = [&]() -> const UnrealEngineLifecycle * {
        if (!inspect_source_recipe || !uses_engine_environment(environment_recipes(file), recipe))
        {
            return nullptr;
        }

        if (!engine)
        {
            engine = inspect_unreal_engine(require_engine_root(o), host);
        }

        return engine->distribution == UnrealBuildDistribution::SourceBuilt ? &*engine : nullptr;
    };
    std::optional<source_control::EditorSource> editor_source;
    const auto verified_editor_source = [&]() -> const source_control::EditorSource & {
        if (!editor_source)
        {
            editor_source =
                source_control::inspect_ugs_source(unreal_project(o, file.engine), require_engine_root(o));
        }

        return *editor_source;
    };
    QualifyBuildTarget discovery;
    const auto qualify = [&](const build::BuildSpecification &spec, const ResolvedPackageOptions &package) {
        if (!discovery)
        {
            discovery = unreal_build_target_resolver(
                require_engine_root(o), unreal_project(o, file.engine), host,
                source_setup_requested || ugs_requested ||
                    (o.command != Command::Run && source_recipe_engine() != nullptr),
                ugs_requested ? &engine : nullptr,
                ugs_requested ? std::optional{verified_editor_source().engine} : std::nullopt);
        }

        return discovery(spec, package);
    };
    const InspectEnvironment inspect =
        [&](const WorkflowEnvironment &selected) -> std::optional<EnvironmentInspection> {
        const auto legacy_package = std::ranges::find_if(selected.steps, [](const auto &step) {
            return step.operation == Operation::Package && step.build && !step.build->target;
        });
        if (legacy_package != selected.steps.end() && !engine_root(o).empty())
        {
            const auto metadata =
                discover_unreal_targets(require_engine_root(o), unreal_project(o, file.engine), selected.host,
                                        source_setup_requested || ugs_requested ||
                                            (o.command != Command::Run && source_recipe_engine() != nullptr));
            const auto decision = metadata.qualify(legacy_package->build->specification);
            if (decision.eligibility == UnrealTargetEligibility::Ambiguous)
            {
                throw std::invalid_argument("Unreal target ambiguous: " + decision.diagnostic);
            }
        }

        const bool qualified_build = has_qualified_build(selected.steps);
        const bool legacy =
            !qualified_build && !selected.setup && selected.recipe == engine_default_environment;
        if (!engine_root(o).empty() && !selected.capabilities.empty())
        {
            const auto *source = source_recipe_engine();
            const bool legacy_source_run =
                o.command == Command::Run && legacy && source && !matches_unreal_source_recipe(*source);
            if (source && !source_setup_requested && !legacy_source_run)
            {
                return inspect_workflow_environment(o, file, selected, true, false, source);
            }

            if (!engine)
            {
                engine = inspect_unreal_engine(require_engine_root(o), host);
            }

            if (o.command != Command::Run && !o.engine.empty() && !engine->metadata_blocker.empty())
            {
                return EnvironmentInspection{.requirements = {},
                                             .unresolved_recipe = engine->metadata_blocker};
            }

            if (source_setup_requested && engine->distribution == UnrealBuildDistribution::SourceBuilt)
            {
                auto preparation = inspect_unreal_source_setup(*engine, host, selected.steps);
                auto evidence = inspect_workflow_environment(o, file, selected, true, !source, source,
                                                             preparation.actions);
                if (source)
                {
                    evidence.checkout_blocker = std::move(preparation.blocker);
                }
                else
                {
                    evidence.unresolved_recipe = std::move(preparation.blocker);
                }

                evidence.engine_setup = std::move(preparation.actions);
                return evidence;
            }

            const auto blocker = source_operation_blocker(*engine, selected.steps);
            if (!blocker.empty())
            {
                return EnvironmentInspection{.requirements = {}, .unresolved_recipe = blocker};
            }
        }

        if (named_doctor)
        {
            return inspect_workflow_environment(
                o, file, selected,
                o.json || qualified_build ||
                    (engine && engine->distribution == UnrealBuildDistribution::SourceBuilt));
        }

        if (legacy && (o.command == Command::Run || engine_root(o).empty()))
        {
            return std::nullopt;
        }

        auto evidence = inspect_workflow_environment(o, file, selected, true);
        if (legacy && !evidence.unresolved_recipe.empty())
        {
            return std::nullopt;
        }

        return evidence;
    };

    const auto package_naming = [&](const ResolvedBuild &build, std::span<const ContextInterpolation> parts) {
        PackageNamingEvidence evidence;
        const auto needs = [&](BuildContextVariable key) {
            return std::ranges::find(parts, key, &ContextInterpolation::key) != parts.end();
        };
        evidence.perforce_source = project_source.perforce;
        if (needs(BuildContextVariable::Revision) || source_report)
        {
            evidence.source_revision = project_source.revision();
        }

        if (source_report && source_report->state == source_control::State::Verified)
        {
            evidence.source_changelist = source_report->change;
        }

        if (needs(BuildContextVariable::EngineVersion) && !engine_root(o).empty())
        {
            if (!engine)
            {
                engine = inspect_unreal_engine(require_engine_root(o), host);
            }

            if (engine->version)
            {
                evidence.engine_version = environment::version_text(*engine->version);
            }
        }

        if (needs(BuildContextVariable::Target) && !build.target && !engine_root(o).empty())
        {
            const auto discovery =
                discover_unreal_targets(require_engine_root(o), unreal_project(o, file.engine), host,
                                        source_setup_requested || ugs_requested ||
                                            (o.command != Command::Run && source_recipe_engine() != nullptr));
            const auto selected = discovery.qualify(build.specification);
            if (selected.target)
            {
                evidence.target = selected.target->name;
            }
        }

        return evidence;
    };

    PlanningOptions planning{.inspect = inspect,
                             .qualify_build = qualify,
                             .find_machine_installation =
                                 [&](auto component, const auto &required) {
                                     const provisioning::MachineInstallPolicy no_policy;
                                     const auto *profile = operator_profile.get();
                                     return provisioning::preview_machine_install(
                                         component, required, profile ? profile->machine_install : no_policy);
                                 },
                             .inspect_package_naming = package_naming,
                             .inspect_editor_source = verified_editor_source};
    if (named_doctor)
    {
        planning.scope = PlanningScope::Workflow;
    }
    else
    {
        planning.find_preparation = [&](const DependencyInspection &dependency) {
            return find_preparation(dependency, operator_profile);
        };
    }

    const auto plan = dh::plan(file, o.name, std::span(&adapter, 1), host, planning);
    const bool source_required =
        source_report && source_report->state != source_control::State::Verified &&
        std::ranges::any_of(plan.steps(), [](const auto &step) {
            return step.operation == Operation::Package && step.package.strict.value_or(false);
        });
    const auto *source_engine = supports_unreal_source_setup(host) && engine &&
                                        engine->distribution == UnrealBuildDistribution::SourceBuilt
                                    ? &*engine
                                    : nullptr;
    if (o.command == Command::Run)
    {
        if (source_required)
        {
            throw std::runtime_error(source_report->diagnostic);
        }

        if (o.managed_setup_only || !plan.environment().machine_installs.empty())
        {
            return run_machine_setup(o, file, plan, operator_profile, source_engine);
        }

        if (source_engine)
        {
            require_machine_recovery_clear();
        }

        if (source_engine && provisioning::has_machine_install_authority())
        {
            std::cerr << "Run Unreal source workflows from a standard worker. "
                         "Use --managed-setup-only for the administrator phase.\n";
            return unsatisfied_dependencies;
        }
    }

    const auto *report =
        engine && (!o.engine.empty() || engine->distribution != UnrealBuildDistribution::Unknown) ? &*engine
                                                                                                  : nullptr;
    const auto destinations =
        named_doctor && file.edition == DefinitionEdition::Format1
            ? Destinations{}
            : publication_destinations(o.file, file, operator_profile, &plan, o.command == Command::Run);
    if (named_doctor)
    {
        const auto result = doctor_workflow(plan, destinations, o.json, report, source_report);
        return source_required ? unsatisfied_dependencies : result;
    }

    if (o.command == Command::Plan)
    {
        print_plan(plan, destinations, o.json, report, source_report);
        return environment_unready(plan.environment()) || source_required ? unsatisfied_dependencies : 0;
    }

    watch_cancellation();
    if (source_report)
    {
        print_project_source(*source_report, false);
    }

    return run(o, file, plan, destinations, operator_profile, source_engine);
}
} // namespace dh::cli

#ifdef _WIN32
int wmain(int argc, wchar_t **wide_argv)
#else
int main(int argc, char **argv)
#endif
{
    try
    {
#ifdef _WIN32
        std::vector<std::string> utf8_arguments;
        utf8_arguments.reserve(static_cast<size_t>(argc));
        for (int index = 0; index < argc; ++index)
        {
            utf8_arguments.push_back(dh::path_utf8(wide_argv[index]));
        }

        std::vector<char *> pointers;
        pointers.reserve(utf8_arguments.size());
        for (auto &argument : utf8_arguments)
        {
            pointers.push_back(argument.data());
        }

        auto **argv = pointers.data();
#endif
        const auto options = dh::cli::options(argc, argv);
        switch (options.command)
        {
        case dh::cli::Command::Version:
            std::cout << dh::cli::executable_name << ' ' << DARKHEPHY_VERSION << '\n';
            return 0;
        case dh::cli::Command::Help:
            dh::cli::print_help();
            return 0;
        default:
            return dh::cli::dispatch(options);
        }
    }
    catch (const dh::cli::MachineRecoveryBlocked &error)
    {
        return dh::cli::report_machine_blocker(error.result);
    }
    catch (const std::invalid_argument &error)
    {
        std::cerr << error.what() << '\n';
        return 2;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 3;
    }
}
