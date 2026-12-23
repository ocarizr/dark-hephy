#include "adapter_internals.hpp"
#include <ostream>
#include <result/throwing_boundary.hpp>
#include <stdexcept>

namespace dh::unreal_detail
{
std::string build_graph_attribute(std::string_view value)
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
                throw std::invalid_argument("Path or branch cannot be represented in the UGS build graph");
            }

            result += letter;
        }
    }

    return result;
}

void write_git_workspace(std::ostream &stream, const std::optional<source_control::GitWorkspace> &workspace)
{
    using artifacts::json_string;
    if (workspace)
    {
        stream << ",\"project_source\":{\"provider\":\"git\",\"cleanliness\":"
               << json_string(
                      dh::legacy::value_or_throw(source_control::cleanliness_name(workspace->cleanliness)));
        if (workspace->revision)
        {
            stream << ",\"revision\":" << json_string(*workspace->revision);
        }

        stream << '}';
    }
}
} // namespace dh::unreal_detail
