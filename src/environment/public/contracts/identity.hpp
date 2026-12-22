#pragma once
#include <compare>
#include <cstdint>
#include <string>
#include <string_view>

namespace dh::environment
{
enum class RequirementKind
{
    tool,
    sdk,
    runtime
};

struct RequirementId
{
    RequirementKind kind;
    std::string name;
    auto operator<=>(const RequirementId &) const = default;
};

// Numeric components compare lexicographically; omitted components are zero.
struct Version
{
    std::uint32_t major{};
    std::uint32_t minor{};
    std::uint32_t patch{};
    std::uint32_t revision{};
    auto operator<=>(const Version &) const = default;
};

inline constexpr std::string_view engine_default_recipe = "engine.default";

struct RecipeId
{
    std::string name;
    auto operator<=>(const RecipeId &) const = default;
};
} // namespace dh::environment
