#include <application/workflow_use_cases.hpp>
#include <iomanip>
#include <platform_contracts/publication_paths.hpp>
#include <sstream>

namespace dh::application
{
namespace
{
Result<std::string> starter_definition(const fs::path &relative_project)
{
    auto encoded = platform::generic_path_to_utf8(relative_project);
    if (auto *error = encoded.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    std::ostringstream quoted_path;
    quoted_path << std::quoted(*encoded.value_if());
    auto project_literal = quoted_path.str();
    for (auto marker = project_literal.find("${"); marker != std::string::npos;
         marker = project_literal.find("${", marker + 3))
    {
        project_literal.insert(marker, 1, '\\');
    }

    return Result<std::string>::success("format 2\nengine unreal { project = " + project_literal + " }\n");
}
} // namespace

Result<fs::path> init(const InitRequest &request, const InitFiles &files)
{
    auto exists = files.exists(request.file);
    if (auto *error = exists.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    if (*exists.value_if())
    {
        return Result<fs::path>::failure({ErrorCode::InvalidInput, "Definition already exists"});
    }

    const auto base = request.file.parent_path();
    auto project =
        request.project.empty() ? files.discover_project(base) : Result<fs::path>::success(request.project);
    if (auto *error = project.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto regular = files.is_project(*project.value_if());
    if (auto *error = regular.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    if (!*regular.value_if())
    {
        return Result<fs::path>::failure(
            {ErrorCode::InvalidInput, "Select an existing .uproject with --project PATH"});
    }

    auto relative = files.relative(*project.value_if(), base);
    if (auto *error = relative.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto data = starter_definition(*relative.value_if());
    if (auto *error = data.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto parsed = dh::parse(*data.value_if());
    if (auto *error = parsed.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto written = files.create(request.file, *data.value_if());
    if (auto *error = written.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto write = *written.value_if();
    if (write == OutputWrite::CannotCreate)
    {
        return Result<fs::path>::failure({ErrorCode::IoFailure, "Cannot create definition"});
    }

    if (write == OutputWrite::Incomplete)
    {
        return Result<fs::path>::failure({ErrorCode::IoFailure, "Incomplete definition write"});
    }

    return Result<fs::path>::success(request.file);
}

namespace
{
Result<bool> has_ugs_config(const fs::path &path, std::string_view expected, const UgsConfigPorts &ports)
{
    auto regular = ports.is_regular_file(path);
    if (auto *error = regular.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    if (!*regular.value_if())
    {
        return Result<bool>::success(false);
    }

    auto previous = ports.read(path);
    if (auto *error = previous.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    return Result<bool>::success(*previous.value_if() == expected);
}
} // namespace

Result<std::optional<std::string>> ugs_config(const UgsConfigRequest &request, const UgsConfigPorts &ports)
{
    auto existing = request.config.empty() ? Result<std::string>::success() : ports.read(request.config);
    if (auto *error = existing.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    auto proposed = ports.configure(*existing.value_if(), request);
    if (auto *error = proposed.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    if (request.output.empty())
    {
        return Result<std::optional<std::string>>::success(std::move(*proposed.value_if()));
    }

    auto unchanged = has_ugs_config(request.output, *proposed.value_if(), ports);
    if (auto *error = unchanged.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    if (*unchanged.value_if())
    {
        return Result<std::optional<std::string>>::success();
    }

    auto written = ports.create(request.output, *proposed.value_if());
    if (auto *error = written.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    const auto write = *written.value_if();
    if (write == OutputWrite::CannotCreate)
    {
        return Result<std::optional<std::string>>::failure(
            {ErrorCode::IoFailure, "Cannot create the proposed UGS configuration at a new path"});
    }

    if (write == OutputWrite::Incomplete)
    {
        return Result<std::optional<std::string>>::failure(
            {ErrorCode::IoFailure, "Failed to write the proposed UGS configuration"});
    }

    return Result<std::optional<std::string>>::success();
}
} // namespace dh::application
