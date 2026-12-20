#include "darkhephy/content_policy/content_policy.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace dh::content
{
namespace
{
using SeveritySpelling = std::pair<Severity, std::string_view>;
constexpr SeveritySpelling severities[]{
    {Severity::Ignore, "ignore"}, {Severity::Report, "report"}, {Severity::Block, "block"}};

bool normalize_path(std::string &path)
{
    if (!path.starts_with('/') || path.find('/', 1) == path.npos || path.find("//") != path.npos)
    {
        return false;
    }

    path = fold_ascii_case(path);
    return std::ranges::all_of(path, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '/';
    });
}

bool covers(std::string_view rule, std::string_view candidate)
{
    return rule == candidate || (rule.ends_with('/') && candidate.starts_with(rule));
}

std::optional<Issue> normalize_paths(std::vector<std::string> &paths, PolicyField field)
{
    for (size_t i = 0; i < paths.size(); ++i)
    {
        auto &path = paths[i];
        if (!normalize_path(path))
        {
            return Issue{"expected an absolute Unreal virtual package or directory path", field, i};
        }

        for (size_t earlier = 0; earlier < i; ++earlier)
        {
            if (paths[earlier] == path)
            {
                return Issue{"duplicate content policy path", field, i};
            }

            if (covers(paths[earlier], path) || covers(path, paths[earlier]))
            {
                return Issue{"overlapping content policy paths", field, i};
            }
        }
    }

    return {};
}
} // namespace

std::string fold_ascii_case(std::string_view path)
{
    std::string canonical(path);
    for (auto &c : canonical)
    {
        if (c >= 'A' && c <= 'Z')
        {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }

    return canonical;
}

std::string_view finding_kind_name(FindingKind kind)
{
    switch (kind)
    {
    case FindingKind::EditorContent:
        return editor_content_field;
    case FindingKind::RestrictedContent:
        return restricted_content_field;
    case FindingKind::UnlistedMaps:
        return unlisted_maps_field;
    }

    throw std::logic_error("Unknown content finding kind");
}

std::vector<Finding> detect(const Policy &policy, std::string_view package,
                            std::span<const EditorRule> editor_rules)
{
    const auto id = fold_ascii_case(package);
    const auto matches = [&](std::string_view path) { return covers(path, id); };
    std::vector<Finding> findings;
    if (policy.editor_content != Severity::Ignore)
    {
        const auto rule = std::ranges::find_if(editor_rules, matches, &EditorRule::path);
        if (rule != editor_rules.end())
        {
            findings.push_back({FindingKind::EditorContent, policy.editor_content, rule->path, rule->reason});
        }
    }

    if (policy.restricted_content != Severity::Ignore && !std::ranges::any_of(policy.allowed_paths, matches))
    {
        const auto rule = std::ranges::find_if(policy.restricted_paths, matches);
        if (rule != policy.restricted_paths.end())
        {
            findings.push_back({FindingKind::RestrictedContent, policy.restricted_content, *rule,
                                "Matches a project restricted path"});
        }
    }

    return findings;
}

Severity decision(std::span<const Finding> findings)
{
    auto result = Severity::Ignore;
    for (const auto &finding : findings)
    {
        if (finding.severity == Severity::Block)
        {
            return Severity::Block;
        }

        if (finding.severity == Severity::Report)
        {
            result = Severity::Report;
        }
    }

    return result;
}

std::optional<Severity> parse_severity(std::string_view spelling)
{
    const auto found = std::ranges::find(severities, spelling, &SeveritySpelling::second);
    return found == std::end(severities) ? std::nullopt : std::optional{found->first};
}

std::string_view severity_name(Severity severity)
{
    const auto found = std::ranges::find(severities, severity, &SeveritySpelling::first);
    if (found == std::end(severities))
    {
        throw std::logic_error("Unknown content policy severity");
    }

    return found->second;
}

std::variant<Policy, Issue> normalize_policy(Policy policy)
{
    if (const auto issue = normalize_paths(policy.restricted_paths, PolicyField::RestrictedPaths))
    {
        return *issue;
    }

    if (const auto issue = normalize_paths(policy.allowed_paths, PolicyField::AllowedPaths))
    {
        return *issue;
    }

    if (policy.restricted_content == Severity::Ignore && !policy.restricted_paths.empty())
    {
        return Issue{"restricted_paths requires restricted_content = report or block",
                     PolicyField::RestrictedContent};
    }

    if (policy.restricted_content != Severity::Ignore && policy.restricted_paths.empty())
    {
        return Issue{"restricted_content requires nonempty restricted_paths", PolicyField::RestrictedPaths};
    }

    for (size_t i = 0; i < policy.allowed_paths.size(); ++i)
    {
        const auto &exception = policy.allowed_paths[i];
        if (!std::ranges::any_of(policy.restricted_paths, [&](const auto &rule) {
                return rule != exception && covers(rule, exception);
            }))
        {
            return Issue{"allowed path must be strictly within a restricted directory",
                         PolicyField::AllowedPaths, i};
        }
    }

    if (policy.editor_content == Severity::Ignore && policy.restricted_content == Severity::Ignore &&
        policy.unlisted_maps == Severity::Ignore)
    {
        return Issue{"content_policy requires at least one report or block rule"};
    }

    return policy;
}
} // namespace dh::content