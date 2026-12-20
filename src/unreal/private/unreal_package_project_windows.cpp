#include "unreal_selected_package.hpp"
#include <fstream>
#include <iomanip>
#include <sstream>

namespace dh::unreal_detail
{
void create_fresh_directory(const fs::path &directory)
{
    if (!fs::create_directory(directory))
    {
        throw std::runtime_error("Package directory already exists: " + directory.string());
    }
}

void write_evidence(const fs::path &path, std::string_view content)
{
    std::ofstream stream(path, std::ios::binary);
    stream << content;
    stream.close();
    if (!stream)
    {
        throw std::runtime_error("Could not write " + path.string());
    }
}

std::string read_evidence(const fs::path &path)
{
    std::ifstream stream(path, std::ios::binary);
    std::ostringstream text;
    text << stream.rdbuf();
    if (!stream || !text)
    {
        throw std::runtime_error("Unreadable or empty evidence: " + path.string());
    }

    auto result = text.str();
    if (result.starts_with("\xef\xbb\xbf"))
    {
        result.erase(0, 3);
    }

    return result;
}

void copy_package_tree(const fs::path &from, const fs::path &to)
{
    require_plain_path(from);
    if (fs::is_regular_file(from))
    {
        fs::copy_file(from, to);
    }
    else if (fs::is_directory(from))
    {
        create_fresh_directory(to);
        for (const auto &entry : fs::directory_iterator(from))
        {
            copy_package_tree(entry.path(), to / entry.path().filename());
        }
    }
    else
    {
        throw std::runtime_error("Unsupported package input: " + from.string());
    }
}

void prepare_package_project(const fs::path &source, const fs::path &project,
                             const dh::ResolvedPackageOptions &options)
{
    create_fresh_directory(project.parent_path());
    copy_package_tree(source, project);
    for (const auto *name : project_inputs)
    {
        const auto path = source.parent_path() / name;
        if (fs::exists(fs::symlink_status(path)))
        {
            copy_package_tree(path, project.parent_path() / name);
        }
    }

    if (options.boot)
    {
        const auto boot = options.boot->asset_id;
        dh::package_id(boot);
        fs::create_directory(project.parent_path() / "Config");
        const auto config = project.parent_path() / "Config/DefaultEngine.ini";
        if (fs::exists(config))
        {
            std::ifstream existing(config, std::ios::binary);
            const std::string content{std::istreambuf_iterator<char>(existing),
                                      std::istreambuf_iterator<char>()};
            if (!existing || content.find('\0') != std::string::npos)
            {
                throw std::runtime_error("Unsupported encoding for " + config.string());
            }
        }

        std::ofstream ini(config, std::ios::binary | std::ios::app);
        ini << "\r\n[/Script/EngineSettings.GameMapsSettings]\r\nGameDefaultMap=" << boot << "\r\n";
        ini.close();
        if (!ini)
        {
            throw std::runtime_error("Could not set invocation-local boot map: " + config.string());
        }
    }
}

dh::PackageGraph read_source_graph(const fs::path &project)
{
    const auto reports = project.parent_path() / "Saved/Reports/AssetRegistryStatePages";
    std::ostringstream pages;
    for (unsigned page = 0;; ++page)
    {
        std::ostringstream name;
        name << "Page_" << std::setw(5) << std::setfill('0') << page << ".txt";
        const auto path = reports / name.str();
        if (!fs::exists(path))
        {
            break;
        }

        const auto content = read_evidence(path);
        pages << content;
        if (!content.ends_with('\n'))
        {
            pages << '\n';
        }
    }

    std::istringstream input(std::move(pages).str());
    return dh::source_package_graph(input);
}

void require_supported_dependencies(const dh::PackageGraph &graph, const dh::ExpectedPackages &expected)
{
    for (const auto &[id, evidence] : expected)
    {
        if (!evidence.required || !id.starts_with("/game/"))
        {
            continue;
        }

        for (const auto *directory : {"/game/__externalactors__/", "/game/__externalobjects__/"})
        {
            const std::string prefix = directory + id.substr(6) + "/";
            const auto candidate = graph.lower_bound(prefix);
            if (candidate != graph.end() && candidate->first.starts_with(prefix))
            {
                throw std::runtime_error("External actor or object dependencies are unsupported for " + id);
            }
        }
    }
}
} // namespace dh::unreal_detail
