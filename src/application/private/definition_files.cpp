#include <application/workflow_use_cases.hpp>
#include <iomanip>
#include <result/throwing_boundary.hpp>
#include <sstream>
#include <stdexcept>

namespace dh::application
{
namespace
{
std::string starter_definition(const fs::path &relative_project)
{
    const auto bytes = relative_project.generic_u8string();
    std::ostringstream quoted_path;
    quoted_path << std::quoted(std::string(bytes.begin(), bytes.end()));
    auto project_literal = quoted_path.str();
    for (auto marker = project_literal.find("${"); marker != std::string::npos;
         marker = project_literal.find("${", marker + 3))
    {
        project_literal.insert(marker, 1, '\\');
    }

    return "format 2\nengine unreal { project = " + project_literal + " }\n";
}
} // namespace

fs::path init(const InitRequest &request, const InitFiles &files)
{
    if (files.exists(request.file))
    {
        throw std::invalid_argument("Definition already exists");
    }

    const auto base = request.file.parent_path();
    const auto project = request.project.empty() ? files.discover_project(base) : request.project;
    if (!files.is_project(project))
    {
        throw std::invalid_argument("Select an existing .uproject with --project PATH");
    }

    const auto data = starter_definition(files.relative(project, base));
    dh::legacy::value_or_throw(dh::parse(data));
    const auto write = files.create(request.file, data);
    if (write == OutputWrite::CannotCreate)
    {
        throw std::runtime_error("Cannot create definition");
    }

    if (write == OutputWrite::Incomplete)
    {
        throw std::runtime_error("Incomplete definition write");
    }

    return request.file;
}

std::optional<std::string> ugs_config(const UgsConfigRequest &request, const UgsConfigPorts &ports)
{
    const auto existing = request.config.empty() ? std::string{} : ports.read(request.config);
    auto proposed = ports.configure(existing, request);
    if (request.output.empty())
    {
        return proposed;
    }

    if (ports.is_regular_file(request.output) && ports.read(request.output) == proposed)
    {
        return std::nullopt;
    }

    const auto write = ports.create(request.output, proposed);
    if (write == OutputWrite::CannotCreate)
    {
        throw std::runtime_error("Cannot create the proposed UGS configuration at a new path");
    }

    if (write == OutputWrite::Incomplete)
    {
        throw std::runtime_error("Failed to write the proposed UGS configuration");
    }

    return std::nullopt;
}
} // namespace dh::application
