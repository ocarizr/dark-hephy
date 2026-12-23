#include <algorithm>
#include <content_policy/contracts/policy.hpp>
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

            if (policy_path_covers(paths[earlier], path) || policy_path_covers(path, paths[earlier]))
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

bool policy_path_covers(std::string_view rule, std::string_view candidate)
{
    return rule == candidate || (rule.ends_with('/') && candidate.starts_with(rule));
}

std::optional<Severity> parse_severity(std::string_view spelling)
{
    const auto found = std::ranges::find(severities, spelling, &SeveritySpelling::second);
    return found == std::end(severities) ? std::nullopt : std::optional{found->first};
}

Result<std::string_view> severity_name(Severity severity)
{
    const auto found = std::ranges::find(severities, severity, &SeveritySpelling::first);
    if (found == std::end(severities))
    {
        return Result<std::string_view>::failure(
            {ErrorCode::InvalidState, "Unknown content policy severity"});
    }

    return Result<std::string_view>::success(found->second);
}

Result<Policy> normalize_policy(Policy policy, const std::function<Error(const Issue &)> &diagnose)
{
    const auto invalid = [&](const Issue &issue) {
        return Result<Policy>::failure(diagnose ? diagnose(issue)
                                                : Error{ErrorCode::InvalidInput, std::string(issue.message)});
    };

    if (const auto issue = normalize_paths(policy.restricted_paths, PolicyField::RestrictedPaths))
    {
        return invalid(*issue);
    }

    if (const auto issue = normalize_paths(policy.allowed_paths, PolicyField::AllowedPaths))
    {
        return invalid(*issue);
    }

    if (policy.restricted_content == Severity::Ignore && !policy.restricted_paths.empty())
    {
        return invalid({"restricted_paths requires restricted_content = report or block",
                        PolicyField::RestrictedContent});
    }

    if (policy.restricted_content != Severity::Ignore && policy.restricted_paths.empty())
    {
        return invalid(
            {"restricted_content requires nonempty restricted_paths", PolicyField::RestrictedPaths});
    }

    for (size_t i = 0; i < policy.allowed_paths.size(); ++i)
    {
        const auto &exception = policy.allowed_paths[i];
        if (!std::ranges::any_of(policy.restricted_paths, [&](const auto &rule) {
                return rule != exception && policy_path_covers(rule, exception);
            }))
        {
            return invalid({"allowed path must be strictly within a restricted directory",
                            PolicyField::AllowedPaths, i});
        }
    }

    if (policy.editor_content == Severity::Ignore && policy.restricted_content == Severity::Ignore &&
        policy.unlisted_maps == Severity::Ignore)
    {
        return invalid({"content_policy requires at least one report or block rule"});
    }

    return Result<Policy>::success(std::move(policy));
}
} // namespace dh::content