#include "adapter_internals.hpp"
#include <fstream>
#include <ostream>
#include <platform_contracts/paths.hpp>

namespace dh::unreal_detail
{
Result<std::string> build_graph_attribute(std::string_view value)
{
    std::string result;
    for (const char letter : value)
    {
        switch (letter)
        {
        case '&':
            result += "&amp;";
            break;
        case '<':
            result += "&lt;";
            break;
        case '"':
            result += "&quot;";
            break;
        default:
            if (letter == '$' || letter == ';' || static_cast<unsigned char>(letter) < 32)
            {
                return Result<std::string>::failure(
                    {ErrorCode::InvalidInput, "Path or branch cannot be represented in the UGS build graph"});
            }

            result += letter;
        }
    }

    return Result<std::string>::success(std::move(result));
}

Result<void> write_evidence(const std::filesystem::path &path, std::string_view content)
{
    std::ofstream stream(path, std::ios::binary);
    stream << content;
    stream.close();
    if (!stream)
    {
        auto name = platform::path_to_utf8(path);
        return Result<void>::failure({ErrorCode::IoFailure, name ? "Could not write " + *name.value_if()
                                                                 : "Could not write Unreal evidence"});
    }

    return Result<void>::success();
}

Result<void> write_git_workspace(std::ostream &stream,
                                 const std::optional<source_control::GitWorkspace> &workspace)
{
    using artifacts::json_string;
    if (workspace)
    {
        auto cleanliness = source_control::cleanliness_name(workspace->cleanliness);
        if (auto *error = cleanliness.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        stream << ",\"project_source\":{\"provider\":\"git\",\"cleanliness\":"
               << json_string(*cleanliness.value_if());
        if (workspace->revision)
        {
            stream << ",\"revision\":" << json_string(*workspace->revision);
        }

        stream << '}';
    }

    return Result<void>::success();
}
} // namespace dh::unreal_detail
