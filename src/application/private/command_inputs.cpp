#include <algorithm>
#include <application/command_ports.hpp>
#include <result/throwing_boundary.hpp>

namespace dh::application
{
void add_input(DefinitionRequest &request, std::string_view assignment)
{
    dh::legacy::value_or_throw(dh::add_input(request.inputs, assignment));
}

std::string_view snapshot_state(const SourceSnapshot &snapshot)
{
    return dh::legacy::value_or_throw(state_name(snapshot.state));
}

bool has_qualified_build(std::span<const ResolvedStep> steps)
{
    return std::ranges::any_of(steps, [](const auto &step) { return step.build && step.build->target; });
}
} // namespace dh::application
