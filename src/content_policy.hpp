#pragma once
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace dh::content
{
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
std::string_view severity_name(Severity severity);

struct Policy
{
    Severity editor_content = Severity::Ignore;
    Severity restricted_content = Severity::Ignore;
    Severity unlisted_maps = Severity::Ignore;
    std::vector<std::string> restricted_paths{};
    std::vector<std::string> allowed_paths{};
    bool operator==(const Policy &) const = default;
};

// Unreal virtual package paths are case-insensitive for policy matching.
std::string fold_ascii_case(std::string_view path);

enum class FindingKind
{
    EditorContent,
    RestrictedContent,
    UnlistedMaps,
};

std::string_view finding_kind_name(FindingKind kind);

struct EditorRule
{
    std::string_view path, reason;
};

struct Finding
{
    FindingKind kind;
    Severity severity;
    std::string_view path, reason;
};

// Ignore indicates that no active rule contributed a finding.
Severity decision(std::span<const Finding> findings);

// The policy and editor catalog supply the storage for the returned rule evidence.
std::vector<Finding> detect(const Policy &policy, std::string_view package,
                            std::span<const EditorRule> editor_rules);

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
std::variant<Policy, Issue> normalize_policy(Policy policy);
} // namespace dh::content