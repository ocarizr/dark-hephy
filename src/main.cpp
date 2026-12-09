#include "language.hpp"
#include "paths.hpp"
#include "unreal.hpp"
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
#include <iterator>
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
constexpr auto state_directory = ".darkhephy";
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

struct CommandSpec
{
    Command command;
    std::string_view spelling;
    bool requires_workflow;
    // All work commands accept --file. These are the command-specific additions.
    std::array<Option, 2> extra_options;
};

constexpr CommandSpec help_command{Command::Help, "--help", false, {}};
constexpr CommandSpec command_specs[]{
    {Command::Init, "init", false, {Option::Project}},
    {Command::Check, "check", false, {}},
    {Command::Doctor, "doctor", false, {Option::Engine}},
    {Command::Plan, "plan", true, {Option::Json}},
    {Command::Run, "run", true, {Option::Engine, Option::Out}},
    help_command,
    {Command::Version, "--version", false, {}},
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
        if (command.requires_workflow)
        {
            std::cout << " NAME";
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
    constexpr CommandSpec unknown{Command::Unknown, "", false, {}};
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
    if (spec.requires_workflow)
    {
        if (i == argc || argv[i] == json_option.spelling)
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

using Destinations = std::map<std::string, fs::path, std::less<>>;
constexpr auto profile_environment = "DARKHEPHY_PROFILE";

Destinations publication_destinations(const Options &o, const dh::Definition &file)
{
    const auto base = o.file.parent_path().lexically_normal();
    std::optional<dh::PublicationProfile> profile;
    if (const auto *name = std::getenv(profile_environment))
    {
        const auto path = dh::from_utf8(name);
        if (!path.is_absolute())
        {
            throw std::invalid_argument("DARKHEPHY_PROFILE must be an absolute file path");
        }

        std::ifstream stream(path, std::ios::binary);
        if (!stream)
        {
            throw std::invalid_argument("Cannot open the operator publication profile");
        }

        const std::string source{std::istreambuf_iterator<char>(stream), {}};
        profile = dh::parse_publication_profile(source);
        const auto workflow = file.pipelines.find(o.name);
        if (o.command == Command::Run && workflow != file.pipelines.end() &&
            std::ranges::any_of(workflow->second,
                                [](const auto &step) { return step.publish_to.has_value(); }) &&
            (!profile->effects.contains("read") || !profile->effects.contains("write_scratch")))
        {
            throw std::invalid_argument(
                "Publishing workflows require read and write_scratch in the operator profile");
        }
    }

    Destinations result;
    for (const auto &[name, store] : file.stores)
    {
        auto root = base;
        if (profile)
        {
            const auto allowed = profile->allowed_roots.find(name);
            if (!profile->effects.contains("publish") || allowed == profile->allowed_roots.end())
            {
                throw std::invalid_argument("Operator profile denies publication to store: " + name);
            }

            root = dh::from_utf8(allowed->second);
            if (!root.is_absolute())
            {
                throw std::invalid_argument("The allowedRoot must be absolute for store: " + name);
            }
        }

        auto path = dh::artifacts::resolve_destination(base, root, store.path.value);
        if (dh::artifacts::contains_path(path, base) || dh::artifacts::contains_path(base / ".git", path) ||
            dh::artifacts::contains_path(base / state_directory, path))
        {
            throw std::invalid_argument("Artifact store overlaps the definition or reserved state: " + name);
        }

        for (const auto &[other, destination] : result)
        {
            if (dh::artifacts::contains_path(destination, path) ||
                dh::artifacts::contains_path(path, destination))
            {
                throw std::invalid_argument("Overlapping artifact stores: " + other + " and " + name);
            }
        }

        result.emplace(name, std::move(path));
    }

    return result;
}

std::string path_utf8(const fs::path &path)
{
    const auto bytes = path.generic_u8string();
    return {bytes.begin(), bytes.end()};
}

void print_plan(const dh::ResolvedPlan &plan, const Destinations &destinations, bool json)
{
    if (!json)
    {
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
        }

        return;
    }

    std::cout << "{\"workflow\":" << std::quoted(plan.workflow())
              << ",\"engine_provider\":" << std::quoted(plan.engine().provider)
              << ",\"host_target\":" << std::quoted(dh::host_target_name(plan.target())) << ",\"steps\":[";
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
    dh::validate_bindings(file);
    const auto destinations = file.stores.empty() ? Destinations{} : publication_destinations(o, file);
    constexpr auto target = dh::current_host_target();
    if (o.command == Command::Check || o.command == Command::Doctor)
    {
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

    auto adapter = dh::unreal_adapter;
    const auto pipeline = file.pipelines.find(o.name);
    if (file.engine.provider == dh::unreal_provider && pipeline != file.pipelines.end() &&
        std::any_of(pipeline->second.begin(), pipeline->second.end(),
                    [](const auto &step) { return step.package.scenes.has_value(); }))
    {
        const auto root = engine_root(o);
        if (!root.empty())
        {
            adapter = dh::unreal_package_adapter(fs::absolute(root), target);
        }
    }

    const auto plan = dh::plan(file, o.name, std::span(&adapter, 1), target);
    if (o.command == Command::Plan)
    {
        print_plan(plan, destinations, o.json);
        return 0;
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
