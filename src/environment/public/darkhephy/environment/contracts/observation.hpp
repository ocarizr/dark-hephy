#pragma once
#include <darkhephy/environment/contracts/identity.hpp>
#include <optional>

namespace dh::environment
{
enum class ObservationState
{
    present,
    missing,
    undetectable
};

struct Observation
{
    ObservationState state;
    std::optional<Version> version;
    std::string detail;
};

} // namespace dh::environment
