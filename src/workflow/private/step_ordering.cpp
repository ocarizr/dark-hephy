#include "planning_context.hpp"
#include <algorithm>
#include <set>
#include <utility>

namespace dh
{
namespace workflow_detail
{
Result<std::vector<Step>> workflow_steps(const Definition &file, std::string_view name)
{
    if (name == preflight_workflow)
    {
        return Result<std::vector<Step>>::success(
            std::vector<Step>{{Operation::BuildEditor}, {Operation::Validate}, {Operation::Test}});
    }

    for (const auto &operation : operations)
    {
        if (operation.spelling == name && name != build_workflow &&
            std::ranges::find(builtin_workflows, name) != std::end(builtin_workflows))
        {
            return Result<std::vector<Step>>::success(std::vector<Step>{{operation.operation}});
        }
    }

    if (auto entry = file.pipelines.find(name); entry != file.pipelines.end())
    {
        return Result<std::vector<Step>>::success(entry->second.steps);
    }

    if (name == build_workflow)
    {
        return Result<std::vector<Step>>::success(std::vector<Step>{{Operation::Build}});
    }

    return Result<std::vector<Step>>::failure(
        {ErrorCode::InvalidInput, "Unknown workflow: " + std::string(name)});
}
} // namespace workflow_detail

} // namespace dh
