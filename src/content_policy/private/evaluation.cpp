#include <algorithm>
#include <content_policy/evaluation.hpp>

namespace dh::content
{
Result<std::string_view> finding_kind_name(FindingKind kind)
{
    switch (kind)
    {
    case FindingKind::EditorContent:
        return Result<std::string_view>::success(editor_content_field);
    case FindingKind::RestrictedContent:
        return Result<std::string_view>::success(restricted_content_field);
    case FindingKind::UnlistedMaps:
        return Result<std::string_view>::success(unlisted_maps_field);
    }

    return Result<std::string_view>::failure({ErrorCode::InvalidState, "Unknown content finding kind"});
}

std::vector<Finding> detect(const Policy &policy, std::string_view package,
                            std::span<const EditorRule> editor_rules)
{
    const auto id = fold_ascii_case(package);
    const auto matches = [&](std::string_view path) { return policy_path_covers(path, id); };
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
} // namespace dh::content
