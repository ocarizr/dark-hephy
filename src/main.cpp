#include "language.hpp"
#include "paths.hpp"
#include "unreal.hpp"
#include "version.hpp"
#include "workflow.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace dh::cli
{
struct Options
{
    std::string command, name;
    fs::path file = "Build.dh", project, engine, out;
};

Options options(int argc, char **argv)
{
    Options o;
    o.command = argc > 1 ? argv[1] : "";
    int i = 2;
    if (o.command == "run" || o.command == "plan")
    {
        if (i == argc)
        {
            throw std::invalid_argument("Expected workflow name");
        }

        o.name = argv[i++];
    }

    std::set<std::string> seen;
    while (i < argc)
    {
        std::string key = argv[i++];
        if (i == argc || !seen.insert(key).second)
        {
            throw std::invalid_argument("Missing value or repeated option: " + key);
        }

        fs::path value = dh::from_utf8(argv[i++]);
        if (key == "--file")
        {
            o.file = value;
        }
        else if (key == "--project" && o.command == "init")
        {
            o.project = value;
        }
        else if (key == "--engine" && (o.command == "run" || o.command == "doctor"))
        {
            o.engine = value;
        }
        else if (key == "--out" && o.command == "run")
        {
            o.out = value;
        }
        else
        {
            throw std::invalid_argument("Unsupported option: " + key);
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

            if (it->is_regular_file() && it->path().extension() == ".uproject")
            {
                if (!project.empty())
                {
                    throw std::invalid_argument("Multiple projects; select --project PATH");
                }

                project = it->path();
            }
        }
    }

    if (project.extension() != ".uproject" || !fs::is_regular_file(project))
    {
        throw std::invalid_argument("Select an existing .uproject with --project PATH");
    }

    auto bytes = fs::relative(project, o.file.parent_path()).generic_u8string();
    std::ostringstream definition;
    definition << "format 1\nengine unreal { project = "
               << std::quoted(std::string(bytes.begin(), bytes.end())) << " }\n";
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
    if (o.command == "init")
    {
        init(o);
        return 0;
    }

    if (o.command != "check" && o.command != "plan" && o.command != "doctor" && o.command != "run")
    {
        throw std::invalid_argument("Unknown command. Run darkhephy --help");
    }

    std::ifstream stream(o.file, std::ios::binary);
    if (!stream)
    {
        throw std::runtime_error("Cannot open " + o.file.string());
    }

    std::ostringstream source;
    source << stream.rdbuf();
    auto file = dh::parse(source.str());
    if (file.engine.provider != "unreal")
    {
        throw std::invalid_argument("Engine adapter unavailable: " + file.engine.provider);
    }

    if (o.command == "check")
    {
        std::cout << "Definition valid\n";
        return 0;
    }

    auto steps = o.command == "doctor" ? std::vector<std::string>{} : dh::plan(file, o.name);
    if (o.command == "plan")
    {
        for (const auto &step : steps)
        {
            std::cout << step << '\n';
        }

        return 0;
    }

    auto project = o.file.parent_path() / dh::from_utf8(file.engine.project);
    if (project.extension() != ".uproject" || !fs::is_regular_file(project))
    {
        throw std::runtime_error("Missing Unreal project: " + project.string());
    }

    auto engine = o.engine;
    if (engine.empty())
    {
        if (auto *path = std::getenv("DARKHEPHY_ENGINE_ROOT"))
        {
            engine = dh::from_utf8(path);
        }
    }

    if (engine.empty())
    {
        throw std::runtime_error("Set DARKHEPHY_ENGINE_ROOT or pass --engine PATH");
    }

    auto tools = dh::locate(fs::absolute(engine));
    if (o.command == "doctor")
    {
        std::cout << "Project " << project << "\nEditor " << tools.editor << "\nUAT " << tools.automation
                  << '\n';
        return 0;
    }

    auto id = std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
    auto out = fs::absolute(o.out.empty() ? o.file.parent_path() / ".darkhephy" / "runs" / id : o.out);
    fs::create_directories(out.parent_path());
    if (!fs::create_directory(out))
    {
        throw std::runtime_error("Output directory already exists: " + out.string());
    }

    size_t index = 0;
    for (const auto &step : steps)
    {
        auto product = out / ("step-" + std::to_string(++index));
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
        if (argc == 2 && std::string_view(argv[1]) == "--version")
        {
            std::cout << "darkhephy " << DARKHEPHY_VERSION << '\n';
            return 0;
        }

        if (argc == 2 && std::string_view(argv[1]) == "--help")
        {
            std::cout << "darkhephy init [--project PATH] | check | doctor | plan NAME | run NAME [--out "
                         "NEW_DIR]\nUse --file PATH to select a definition. doctor/run accept --engine "
                         "UE_ROOT.\nBuilt-in workflows: preflight, validate, test, package\n";
            return 0;
        }

        return dh::cli::dispatch(dh::cli::options(argc, argv));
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
