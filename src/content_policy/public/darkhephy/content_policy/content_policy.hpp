#pragma once
#include "darkhephy/content_policy/content_policy_definition.hpp"
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace dh::content
{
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

} // namespace dh::content