#include "darkhephy/application/application_commands.hpp"
#include <algorithm>

namespace dh::application
{
void add_input(DefinitionRequest &request, std::string_view assignment)
{
    dh::add_input(request.inputs, assignment);
}

std::string_view snapshot_state(const SourceSnapshot &snapshot)
{
    return state_name(snapshot.state);
}

bool has_qualified_build(std::span<const ResolvedStep> steps)
{
    return std::ranges::any_of(steps, [](const auto &step) { return step.build && step.build->target; });
}
} // namespace dh::application
