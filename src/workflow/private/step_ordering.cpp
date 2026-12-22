#include "planning_context.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

namespace dh
{
namespace workflow_detail
{
std::vector<Step> workflow_steps(const Definition &file, std::string_view name)
{
    if (name == preflight_workflow)
    {
        return {{Operation::BuildEditor}, {Operation::Validate}, {Operation::Test}};
    }

    for (const auto &operation : operations)
    {
        if (operation.spelling == name && name != build_workflow &&
            std::ranges::find(builtin_workflows, name) != std::end(builtin_workflows))
        {
            return {{operation.operation}};
        }
    }

    if (auto entry = file.pipelines.find(name); entry != file.pipelines.end())
    {
        return entry->second.steps;
    }

    if (name == build_workflow)
    {
        return {{Operation::Build}};
    }

    throw std::invalid_argument("Unknown workflow: " + std::string(name));
}
} // namespace workflow_detail

} // namespace dh
