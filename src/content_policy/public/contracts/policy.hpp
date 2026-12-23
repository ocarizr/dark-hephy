#pragma once
#include <cstddef>
#include <functional>
#include <optional>
#include <result/result.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace dh::content
{
struct PolicyId
{
    std::string name;
    bool operator==(const PolicyId &) const = default;
};

inline constexpr std::string_view policy_keyword = "content_policy";
inline constexpr std::string_view policy_reference_type = "a content_policy reference";
inline constexpr std::string_view editor_content_field = "editor_content";
inline constexpr std::string_view restricted_content_field = "restricted_content";
inline constexpr std::string_view unlisted_maps_field = "unlisted_maps";
inline constexpr std::string_view restricted_paths_field = "restricted_paths";
inline constexpr std::string_view allowed_paths_field = "allowed_paths";

enum class Severity
{
    Ignore,
    Report,
    Block,
};

std::optional<Severity> parse_severity(std::string_view spelling);
Result<std::string_view> severity_name(Severity severity);

struct Policy
{
    Severity editor_content = Severity::Ignore;
    Severity restricted_content = Severity::Ignore;
    Severity unlisted_maps = Severity::Ignore;
    std::vector<std::string> restricted_paths{};
    std::vector<std::string> allowed_paths{};
    bool operator==(const Policy &) const = default;
};

enum class PolicyField
{
    EditorContent,
    RestrictedContent,
    UnlistedMaps,
    RestrictedPaths,
    AllowedPaths,
};

struct Issue
{
    std::string_view message;
    std::optional<PolicyField> field{};
    std::optional<size_t> path_index{};
};

// Returns a validated policy with canonical virtual paths or the first rule error.
std::string fold_ascii_case(std::string_view path);
bool policy_path_covers(std::string_view rule, std::string_view candidate);
Result<Policy> normalize_policy(Policy policy, const std::function<Error(const Issue &)> &diagnose = {});
} // namespace dh::content
