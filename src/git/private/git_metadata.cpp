#include "git_metadata.hpp"
#include <algorithm>
#include <darkhephy/platform_contracts/paths.hpp>
#include <fstream>
#include <sstream>

namespace dh::source_control
{
namespace fs = std::filesystem;
using namespace std::string_view_literals;

static std::string read_line(const fs::path &path)
{
    std::ifstream input(path, std::ios::binary);
    std::string line;
    std::getline(input, line);
    if (line.ends_with('\r'))
    {
        line.pop_back();
    }

    return line;
}

static bool is_git_object_id(std::string_view text)
{
    constexpr auto hex = "0123456789abcdef"sv;
    return (text.size() == 40 || text.size() == 64) && text.find_first_not_of(hex) == text.npos &&
           text.find_first_not_of('0') != text.npos;
}

git_detail::Repository git_detail::repository(const fs::path &root)
{
    auto git = root / ".git";
    constexpr auto gitdir = "gitdir: "sv;
    if (fs::is_regular_file(git))
    {
        const auto link = read_line(git);
        if (!link.starts_with(gitdir) || link.size() == gitdir.size())
        {
            return {};
        }

        git = root / from_utf8(std::string_view(link).substr(gitdir.size()));
    }

    const auto common = read_line(git / "commondir");
    return {git, common.empty() ? git : git / from_utf8(common)};
}

std::optional<std::string> git_head_revision(const fs::path &root)
{
    const auto [git, common] = git_detail::repository(root);
    if (git.empty())
    {
        return {};
    }

    constexpr auto ref = "ref: "sv;
    const auto head = read_line(git / "HEAD");
    if (is_git_object_id(head))
    {
        return head;
    }

    if (!head.starts_with("ref: refs/") || head.find_first_of("\\: \t", ref.size()) != head.npos)
    {
        return {};
    }

    const auto name = std::string_view(head).substr(ref.size());
    const auto relative = from_utf8(name);
    if (std::ranges::find(relative, fs::path("..")) != relative.end())
    {
        return {};
    }

    const auto loose = read_line(common / relative);
    if (is_git_object_id(loose))
    {
        return loose;
    }

    if (fs::exists(common / relative))
    {
        return {};
    }

    std::optional<std::string> revision;
    std::ifstream packed(common / "packed-refs");
    for (std::string line; std::getline(packed, line);)
    {
        std::istringstream row(line);
        std::string hash, entry;
        if (row >> hash >> entry && entry == name)
        {
            if (revision || !is_git_object_id(hash))
            {
                return {};
            }

            revision = hash;
        }
    }

    return revision;
}

fs::path git_project_root(const fs::path &descriptor)
{
    for (auto directory = fs::canonical(descriptor).parent_path(); !directory.empty();
         directory = directory.parent_path())
    {
        if (fs::exists(fs::symlink_status(directory / ".git")))
        {
            return directory;
        }

        if (directory == directory.root_path())
        {
            break;
        }
    }

    return {};
}
} // namespace dh::source_control
