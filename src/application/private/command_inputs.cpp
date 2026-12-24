#include <algorithm>
#include <application/command_ports.hpp>

namespace dh::application
{
Result<void> add_input(DefinitionRequest &request, std::string_view assignment)
{
    return dh::add_input(request.inputs, assignment);
}

Result<std::string_view> snapshot_state(const SourceSnapshot &snapshot)
{
    return state_name(snapshot.state);
}

bool has_qualified_build(std::span<const ResolvedStep> steps)
{
    return std::ranges::any_of(steps, [](const auto &step) { return step.build && step.build->target; });
}
} // namespace dh::application
