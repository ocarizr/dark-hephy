#include "workflow.hpp"

namespace dh
{
std::vector<std::string> plan(const Definition &file, const std::string &name)
{
    if (name == "preflight")
    {
        return {"build_editor", "validate", "test"};
    }

    if (name == "package" || name == "validate" || name == "test")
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
