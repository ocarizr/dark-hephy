#include "cli_publication.hpp"
#include "dependency_inspection.hpp"
#include "language.hpp"
#include "paths.hpp"
#include "unreal.hpp"
#include "unreal_environment.hpp"
#include "version.hpp"
#include "workflow.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>
#include <utility>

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
};

constexpr auto executable_name = "darkhephy";
constexpr auto default_definition = "Build.dh";
constexpr auto engine_root_environment = "DARKHEPHY_ENGINE_ROOT";
constexpr auto run_directory = "runs";
constexpr auto step_directory_prefix = "step-";
constexpr dh::EngineAdapter adapters[]{dh::unreal_adapter};

struct Options
{
    Command command = Command::Unknown;
    std::string name;
    fs::path file = default_definition, project, engine, out;
    bool json = false;
};

struct OptionSpec
{
    Option option;
    std::string_view spelling;
    std::string_view value_name;
    fs::path Options::*destination;
    bool Options::*flag = nullptr;
};

constexpr OptionSpec file_option{Option::File, "--file", "PATH", &Options::file};
constexpr OptionSpec project_option{Option::Project, "--project", "PATH", &Options::project};
constexpr OptionSpec engine_option{Option::Engine, "--engine", "UE_ROOT", &Options::engine};
constexpr OptionSpec out_option{Option::Out, "--out", "NEW_DIR", &Options::out};
constexpr OptionSpec json_option{Option::Json, "--json", {}, nullptr, &Options::json};
constexpr OptionSpec option_specs[]{file_option, project_option, engine_option, out_option, json_option};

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
    std::array<Option, 2> extra_options;
};

constexpr CommandSpec help_command{Command::Help, "--help", WorkflowArgument::None, {}};
constexpr CommandSpec command_specs[]{
    {Command::Init, "init", WorkflowArgument::None, {Option::Project}},
    {Command::Check, "check", WorkflowArgument::None, {}},
    {Command::Doctor, "doctor", WorkflowArgument::Optional, {Option::Engine}},
    {Command::Plan, "plan", WorkflowArgument::Required, {Option::Json}},
    {Command::Run, "run", WorkflowArgument::Required, {Option::Engine, Option::Out}},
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
           (option == Option::File ||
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
            (known && !seen.insert(option->option).second))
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
        else
        {
            o.*(option->destination) = dh::from_utf8(argv[i++]);
        }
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
    std::ostringstream definition;
    definition << "format " << dh::definition_format_version << "\nengine " << dh::unreal_provider
               << " { project = " << std::quoted(std::string(bytes.begin(), bytes.end())) << " }\n";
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
    }

    std::cout << '}';
}

std::string path_utf8(const fs::path &path)
{
    const auto bytes = path.generic_u8string();
    return {bytes.begin(), bytes.end()};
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
        std::cout << "environment " << plan.recipe << " (" << status_name(plan.status) << ")\n";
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
    if (!json)
    {
        if (plan.status == EnvironmentPlanStatus::Ready)
        {
            std::cout << "  No preparation needed\n";
        }

        for (const auto &action : plan.actions)
        {
            std::cout << "  " << activate_staged_dependency << ' ' << environment::kind_name(action.id.kind)
                      << ' ' << action.id.name << ' ' << environment::version_text(action.version)
                      << " (read " << action.source << ", write " << action.destination << ")\n";
        }

        return;
    }

    using artifacts::json_string;
    std::cout << ",\"setup\":{\"actions\":[";
    std::string_view separator;
    for (const auto &action : plan.actions)
    {
        std::cout << separator << "{\"action\":" << json_string(activate_staged_dependency)
                  << ",\"kind\":" << json_string(environment::kind_name(action.id.kind))
                  << ",\"name\":" << json_string(action.id.name)
                  << ",\"version\":" << json_string(environment::version_text(action.version))
                  << ",\"effects\":[\"read\",\"write\"],\"source\":" << json_string(action.source)
                  << ",\"destination\":" << json_string(action.destination) << '}';
        separator = ",";
    }

    std::cout << "]}";
}

void print_plan(const dh::ResolvedPlan &plan, const Destinations &destinations, bool json)
{
    if (!json)
    {
        print_environment(plan.environment(), false);
        for (const auto &step : plan.steps())
        {
            std::cout << dh::operation_name(step.operation);
            if (step.publish)
            {
                const auto &effect = *step.publish;
                std::cout << " package step " << effect.package_step << " -> " << effect.store << " ("
                          << path_utf8(destinations.at(effect.store)) << ")";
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
              << ",\"host_target\":" << std::quoted(dh::host_target_name(plan.target()));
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
            std::cout << capability_separator << std::quoted(dh::capability_name(capability));
            capability_separator = ",";
        }

        std::cout << ']';
        if (!step.package.scenes.empty() || step.package.boot || step.package.strict)
        {
            print_package_options(step.package);
        }

        if (step.publish)
        {
            const auto &effect = *step.publish;
            std::cout << ",\"publish\":{\"effect\":\"write\",\"provider\":\"directory\",\"to\":"
                      << dh::artifacts::json_string(effect.store)
                      << ",\"path\":" << dh::artifacts::json_string(path_utf8(destinations.at(effect.store)))
                      << ",\"package_step\":" << effect.package_step << '}';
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

InstalledUnreal locate_unreal(const Options &o, const dh::EngineResource &resource, dh::HostTarget target)
{
    auto project = o.file.parent_path() / dh::from_utf8(resource.project);
    if (project.extension() != dh::unreal_project_extension || !fs::is_regular_file(project))
    {
        throw std::runtime_error("Missing Unreal project: " + project.string());
    }

    const auto engine = engine_root(o);
    if (engine.empty())
    {
        throw std::runtime_error("Set " + std::string(engine_root_environment) + " or pass " +
                                 std::string(engine_option.spelling) + " PATH");
    }

    return {std::move(project), dh::locate(fs::absolute(engine), target)};
}

int run(const Options &o, const dh::ResolvedPlan &plan, const Destinations &destinations)
{
    const auto installed = locate_unreal(o, plan.engine(), plan.target());
    auto id = std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    auto out =
        fs::absolute(o.out.empty() ? o.file.parent_path() / state_directory / run_directory / id : o.out);
    if (std::any_of(plan.steps().begin(), plan.steps().end(),
                    [](const auto &step) { return !step.package.scenes.empty(); }))
    {
        dh::validate_unreal_package_output(installed.project, out);
    }

    const auto resolved_out = fs::weakly_canonical(out);
    std::map<size_t, std::optional<dh::artifacts::VerifiedProduct>> publication_products;
    for (const auto &step : plan.steps())
    {
        if (step.publish)
        {
            const auto &store = destinations.at(step.publish->store);
            if (dh::artifacts::contains_path(store, resolved_out) ||
                dh::artifacts::contains_path(resolved_out, store) ||
                dh::artifacts::contains_path(store, fs::canonical(installed.project)))
            {
                throw std::invalid_argument("Artifact store overlaps the run output or Unreal project");
            }

            dh::validate_unreal_package_output(installed.project, store);
            publication_products.try_emplace(step.publish->package_step);
        }
    }

    fs::create_directories(out.parent_path());
    if (!fs::create_directory(out))
    {
        throw std::runtime_error("Output directory already exists: " + out.string());
    }

    const auto status = dh::execute_plan(plan, [&](const dh::ResolvedStep &step, size_t index) {
        const auto name = dh::operation_name(step.operation);
        auto product = out / (step_directory_prefix + std::to_string(index));
        if (step.publish)
        {
            const auto &effect = *step.publish;
            const auto &verified = publication_products.at(effect.package_step);
            if (!verified)
            {
                throw std::logic_error("Publish did not receive a verified package product");
            }

            const auto receipt =
                dh::artifacts::put_verified(destinations.at(effect.store), effect.store, *verified);
            std::cout << name << " -> " << receipt.directory / dh::artifacts::receipt_filename << std::endl;
            return 0;
        }

        const auto requested = publication_products.find(index);
        auto *verified = requested == publication_products.end() ? nullptr : &requested->second;
        std::cout << name << " -> " << product << std::endl;
        if (dh::execute(installed.tools, step, plan.target(), installed.project, product, verified) != 0)
        {
            std::cerr << name << " failed\n";
            return 1;
        }

        return 0;
    });
    if (status != 0)
    {
        return status;
    }

    std::cout << "Succeeded: " << out << '\n';
    return 0;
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
                                                   const WorkflowEnvironment &selected, bool preview)
{
    auto catalog = environment_recipes(file);
    const environment::RecipeId engine_default{std::string(engine_default_environment)};
    const environment::RecipeId recipe{std::string(selected.recipe)};
    catalog.push_back({engine_default, {}, {}, {}, {}});
    auto resolution = environment::resolve(catalog, std::span(&recipe, 1));
    require_resolved(resolution);
    catalog.pop_back();

    EnvironmentInspection evidence;
    fs::path engine;
    if (!selected.capabilities.empty() && uses_engine_environment(catalog, selected.recipe))
    {
        try
        {
            const auto platform = current_unreal_environment_platform();
            if (platform != UnrealEnvironmentPlatform::Win64)
            {
                throw std::runtime_error(
                    "Unreal engine.default requires a Windows x64 host and Win64 target");
            }

            engine = engine_root(o);
            if (engine.empty())
            {
                auto message = "Set " + std::string(engine_root_environment);
                if (!preview)
                {
                    message += " or pass " + option_usage(engine_option);
                }

                throw std::runtime_error(message);
            }

            engine = fs::absolute(engine);
            resolution = resolve_unreal_environment(identify_unreal_environment(engine), platform, platform,
                                                    selected.capabilities, catalog, selected.recipe)
                             .requirements;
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
    for (const auto &[id, requirement] : require_resolved(resolution))
    {
        const auto from_engine = std::ranges::any_of(
            requirement.sources, [&](const auto &source) { return source.recipe == engine_default; });
        auto observation = from_engine ? observe_unreal_requirement(engine, id, requirement.versions)
                                       : observe_custom_requirement(root, id);
        evidence.requirements.push_back(
            {id, environment::inspect(requirement.versions, std::move(observation)), from_engine});
    }

    return evidence;
}

Preparation find_staged_preparation(const DependencyInspection &dependency, OperatorProfile &operator_profile)
{
    using enum PreparationFailure;
    const auto &[id, inspection, from_engine] = dependency;
    const auto version = inspection.required.minimum();
    if (from_engine || !version || inspection.required.maximum() != version)
    {
        return PreparationUnavailable{Unavailable, "No supported preparation for this requirement"};
    }

    const auto *profile = operator_profile.get();
    if (!profile)
    {
        return PreparationUnavailable{Denied, "The operator profile does not authorize this preparation"};
    }

    const auto grant = profile->preparation.find(id);
    if (grant == profile->preparation.end() || grant->second.version != version)
    {
        return PreparationUnavailable{Denied, "The operator profile does not authorize this preparation"};
    }

    const auto root = worker_dependency_root();
    const auto staged = from_utf8(grant->second.source_root);
    const auto relative = path_utf8(dependency_installation({}, id));
    try
    {
        if (!staged.is_absolute())
        {
            return PreparationUnavailable{Unavailable, "The staged dependency sourceRoot must be absolute"};
        }

        const auto source = artifacts::resolve_destination(staged, staged, relative);
        const auto destination = artifacts::resolve_destination(root, root, relative);
        if (artifacts::contains_path(source, destination) || artifacts::contains_path(destination, source))
        {
            return PreparationUnavailable{Unavailable, "The staged dependency and destination overlap"};
        }

        if (fs::exists(fs::symlink_status(destination)))
        {
            return PreparationUnavailable{Unavailable, "The dependency destination already exists"};
        }

        const auto observed = observe_custom_requirement(staged, id);
        if (observed.state != environment::ObservationState::present || observed.version != version)
        {
            auto reason = "A matching staged dependency is unavailable. " + observed.detail;
            if (observed.version)
            {
                reason += " (staged version " + environment::version_text(*observed.version) + ")";
            }

            return PreparationUnavailable{Unavailable, std::move(reason)};
        }

        return StagedActivation{id, *version, path_utf8(source), path_utf8(destination)};
    }
    catch (const std::invalid_argument &error)
    {
        return PreparationUnavailable{Unavailable,
                                      "Cannot resolve staged dependency paths. " + std::string(error.what())};
    }
    catch (const fs::filesystem_error &error)
    {
        return PreparationUnavailable{Unavailable,
                                      "Cannot resolve staged dependency paths. " + std::string(error.what())};
    }
}

constexpr auto unsatisfied_dependencies = 3;

int doctor_workflow(const Options &o, const Definition &file)
{
    const auto selected = workflow_environment(file, o.name);
    resolve_adapter(adapters, file.engine.provider);
    const auto evidence = inspect_workflow_environment(o, file, selected, false);
    if (evidence.requirements.empty())
    {
        std::cout << "No dependency requirements\n";
        return 0;
    }

    bool satisfied = true;
    for (const auto &dependency : evidence.requirements)
    {
        const auto state = dependency.inspection.state;
        satisfied &= state == environment::InspectionState::satisfied;
        print_dependency(dependency);
        if (!dependency.from_engine && state == environment::InspectionState::incompatible)
        {
            std::cout << ". Use the required dependency version in " << dependency_root_variable;
        }

        std::cout << '\n';
    }

    return satisfied ? 0 : unsatisfied_dependencies;
}

int dispatch(const Options &o)
{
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
    const auto file = dh::parse(source.str());
    if (o.command == Command::Doctor && !o.name.empty())
    {
        return doctor_workflow(o, file);
    }

    dh::validate_bindings(file);
    OperatorProfile operator_profile(std::getenv(profile_environment));
    const auto base = o.file.parent_path().lexically_normal();
    constexpr auto target = dh::current_host_target();
    if (o.command == Command::Check || o.command == Command::Doctor)
    {
        if (o.command == Command::Check)
        {
            publication_destinations(base, file, operator_profile);
        }

        dh::resolve_adapter(adapters, file.engine.provider);
        if (o.command == Command::Check)
        {
            std::cout << "Definition valid\n";
        }
        else
        {
            const auto [project, tools] = locate_unreal(o, file.engine, target);
            std::cout << "Project " << project << "\nEditor " << tools.editor << "\nUAT " << tools.automation
                      << '\n';
        }

        return 0;
    }

    if (o.command == Command::Run)
    {
        dh::require_supported_environment(file, o.name);
    }

    auto adapter = dh::unreal_adapter;
    const auto pipeline = file.pipelines.find(o.name);
    if (file.engine.provider == dh::unreal_provider && pipeline != file.pipelines.end() &&
        std::any_of(pipeline->second.steps.begin(), pipeline->second.steps.end(),
                    [](const auto &step) { return step.package.scenes.has_value(); }))
    {
        const auto root = engine_root(o);
        if (!root.empty())
        {
            adapter = dh::unreal_package_adapter(fs::absolute(root), target);
        }
    }

    InspectEnvironment inspect;
    if (o.command == Command::Plan)
    {
        inspect = [&](const WorkflowEnvironment &selected) -> std::optional<EnvironmentInspection> {
            const auto legacy = !selected.setup && selected.recipe == engine_default_environment;
            if (legacy && engine_root(o).empty())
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
    }

    const auto plan = dh::plan(file, o.name, std::span(&adapter, 1), target, inspect,
                               [&](const DependencyInspection &dependency) {
                                   return find_staged_preparation(dependency, operator_profile);
                               });
    const auto destinations =
        publication_destinations(base, file, operator_profile, &plan, o.command == Command::Run);
    if (o.command == Command::Plan)
    {
        print_plan(plan, destinations, o.json);
        const auto status = plan.environment().status;
        return status == EnvironmentPlanStatus::Blocked || status == EnvironmentPlanStatus::Unknown
                   ? unsatisfied_dependencies
                   : 0;
    }

    return run(o, plan, destinations);
}
} // namespace dh::cli

int main(int argc, char **argv)
{
    try
    {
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
