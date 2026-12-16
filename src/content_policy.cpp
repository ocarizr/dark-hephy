#include "content_policy.hpp"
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

    for (auto &c : path)
    {
        if (c >= 'A' && c <= 'Z')
        {
            c = static_cast<char>(c - 'A' + 'a');
        }

        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '/'))
        {
            return false;
        }
    }

    return true;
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

    if (policy.editor_content == Severity::Ignore && policy.restricted_content == Severity::Ignore)
    {
        return Issue{"content_policy requires at least one report or block rule"};
    }

    return policy;
}
} // namespace dh::content