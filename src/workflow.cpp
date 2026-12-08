#include "workflow.hpp"

namespace dh
{
std::vector<std::string> plan(const Definition &file, const std::string &name)
{
    if (name == preflight_workflow)
    {
        return {"build_editor", "validate", "test"};
    }

    if (name == package_workflow || name == validate_workflow || name == test_workflow)
    {
        return {name};
    }

    if (auto entry = file.pipelines.find(name); entry != file.pipelines.end())
    {
        return entry->second;
    }

    throw std::invalid_argument("Unknown workflow: " + name);
}
} // namespace dh
