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
};

constexpr auto executable_name = "darkhephy";
constexpr auto default_definition = "Build.dh";
constexpr auto engine_root_environment = "DARKHEPHY_ENGINE_ROOT";
constexpr auto state_directory = ".darkhephy";
constexpr auto run_directory = "runs";
constexpr auto step_directory_prefix = "step-";

struct Options
{
    Command command = Command::Unknown;
    std::string name;
    fs::path file = default_definition, project, engine, out;
};

struct OptionSpec
{
    Option option;
    std::string_view spelling;
    std::string_view value_name;
    fs::path Options::*destination;
};

constexpr OptionSpec file_option{Option::File, "--file", "PATH", &Options::file};
constexpr OptionSpec project_option{Option::Project, "--project", "PATH", &Options::project};
constexpr OptionSpec engine_option{Option::Engine, "--engine", "UE_ROOT", &Options::engine};
constexpr OptionSpec out_option{Option::Out, "--out", "NEW_DIR", &Options::out};
constexpr OptionSpec option_specs[]{file_option, project_option, engine_option, out_option};

struct CommandSpec
{
    Command command;
    std::string_view spelling;
    bool requires_workflow;
    // All commands with path options accept --file. These are the command-specific additions.
    std::array<Option, 2> extra_options;
};

constexpr CommandSpec help_command{Command::Help, "--help", false, {}};
constexpr CommandSpec command_specs[]{
    {Command::Init, "init", false, {Option::Project}},
    {Command::Check, "check", false, {}},
    {Command::Doctor, "doctor", false, {Option::Engine}},
    {Command::Plan, "plan", true, {}},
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
                std::cout << " [" << option.spelling << ' ' << option.value_name << ']';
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
              << ".\nBuilt-in workflows: " << dh::preflight_workflow << ", " << dh::validate_workflow << ", "
              << dh::test_workflow << ", " << dh::package_workflow << '\n';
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
        if (i == argc)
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
        if (i == argc || (option != std::end(option_specs) && !seen.insert(option->option).second))
        {
            throw std::invalid_argument("Missing value or repeated option: " + std::string(key));
        }

        auto value = dh::from_utf8(argv[i++]);
        if (option == std::end(option_specs) || !accepts(spec, option->option))
        {
            throw std::invalid_argument("Unsupported option: " + std::string(key));
        }

        o.*(option->destination) = std::move(value);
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
    auto file = dh::parse(source.str());
    if (file.engine.provider != dh::unreal_provider)
    {
        throw std::invalid_argument("Engine adapter unavailable: " + file.engine.provider);
    }

    if (o.command == Command::Check)
    {
        std::cout << "Definition valid\n";
        return 0;
    }

    auto steps = o.command == Command::Doctor ? std::vector<std::string>{} : dh::plan(file, o.name);
    if (o.command == Command::Plan)
    {
        for (const auto &step : steps)
        {
            std::cout << step << '\n';
        }

        return 0;
    }

    auto project = o.file.parent_path() / dh::from_utf8(file.engine.project);
    if (project.extension() != dh::unreal_project_extension || !fs::is_regular_file(project))
    {
        throw std::runtime_error("Missing Unreal project: " + project.string());
    }

    auto engine = o.engine;
    if (engine.empty())
    {
        if (auto *path = std::getenv(engine_root_environment))
        {
            engine = dh::from_utf8(path);
        }
    }

    if (engine.empty())
    {
        throw std::runtime_error("Set " + std::string(engine_root_environment) + " or pass " +
                                 std::string(engine_option.spelling) + " PATH");
    }

    auto tools = dh::locate(fs::absolute(engine));
    if (o.command == Command::Doctor)
    {
        std::cout << "Project " << project << "\nEditor " << tools.editor << "\nUAT " << tools.automation
                  << '\n';
        return 0;
    }

    auto id = std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    auto out =
        fs::absolute(o.out.empty() ? o.file.parent_path() / state_directory / run_directory / id : o.out);
    fs::create_directories(out.parent_path());
    if (!fs::create_directory(out))
    {
        throw std::runtime_error("Output directory already exists: " + out.string());
    }

    size_t index = 0;
    for (const auto &step : steps)
    {
        auto product = out / (step_directory_prefix + std::to_string(++index));
        std::cout << step << " -> " << product << std::endl;
        if (dh::execute(tools, step, project, product) != 0)
        {
            std::cerr << step << " failed\n";
            return 1;
        }
    }

    std::cout << "Succeeded: " << out << '\n';
    return 0;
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
