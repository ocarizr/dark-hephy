#include "repository_metadata.hpp"
#include <algorithm>
#include <fstream>
#include <platform_contracts/paths.hpp>
#include <sstream>

namespace dh::source_control
{
namespace fs = std::filesystem;
using namespace std::string_view_literals;

Error git_detail::metadata_error(std::string_view operation, const std::error_code &status)
{
    return {ErrorCode::IoFailure, std::string(operation) + ": " + status.message()};
}

Result<bool> git_detail::entry_exists(const fs::path &path)
{
    std::error_code status;
    const auto entry = fs::symlink_status(path, status);
    if (status && status != std::errc::no_such_file_or_directory)
    {
        return Result<bool>::failure(metadata_error("Cannot inspect Git metadata", status));
    }

    return Result<bool>::success(fs::exists(entry));
}

namespace
{
Result<std::optional<std::string>> read_line(const fs::path &path)
{
    auto exists = git_detail::entry_exists(path);
    if (auto *error = exists.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    if (!*exists.value_if())
    {
        return Result<std::optional<std::string>>::success();
    }

    std::ifstream input(path, std::ios::binary);
    std::string line;
    if (!input || (!std::getline(input, line) && (!input.eof() || input.bad())))
    {
        return Result<std::optional<std::string>>::failure(
            {ErrorCode::IoFailure, "Cannot read Git metadata"});
    }

    if (line.ends_with('\r'))
    {
        line.pop_back();
    }

    return Result<std::optional<std::string>>::success(std::move(line));
}

bool is_git_object_id(std::string_view text)
{
    constexpr auto hex = "0123456789abcdef"sv;
    return (text.size() == 40 || text.size() == 64) && text.find_first_not_of(hex) == text.npos &&
           text.find_first_not_of('0') != text.npos;
}

Result<std::optional<std::string>> packed_revision(const fs::path &path, std::string_view name)
{
    auto present = git_detail::entry_exists(path);
    if (auto *error = present.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    if (!*present.value_if())
    {
        return Result<std::optional<std::string>>::success();
    }

    std::ifstream packed(path, std::ios::binary);
    std::optional<std::string> revision;
    for (std::string line; std::getline(packed, line);)
    {
        std::istringstream row(line);
        std::string hash, entry;
        if (row >> hash >> entry && entry == name)
        {
            if (revision || !is_git_object_id(hash))
            {
                return Result<std::optional<std::string>>::success();
            }

            revision = hash;
        }
    }

    if (!packed.eof() || packed.bad())
    {
        return Result<std::optional<std::string>>::failure(
            {ErrorCode::IoFailure, "Cannot read packed Git refs"});
    }

    return Result<std::optional<std::string>>::success(std::move(revision));
}

Result<std::optional<git_detail::Repository>> repository_common(const fs::path &git)
{
    auto common = read_line(git / "commondir");
    if (auto *error = common.error_if())
    {
        return Result<std::optional<git_detail::Repository>>::failure(std::move(*error));
    }

    const auto &line = *common.value_if();
    if (!line || line->empty())
    {
        return Result<std::optional<git_detail::Repository>>::success(git_detail::Repository{git, git});
    }

    auto target = platform::path_from_utf8(*line);
    if (auto *error = target.error_if())
    {
        return Result<std::optional<git_detail::Repository>>::failure(std::move(*error));
    }

    return Result<std::optional<git_detail::Repository>>::success(
        git_detail::Repository{git, git / *target.value_if()});
}
} // namespace

Result<std::optional<git_detail::Repository>> git_detail::repository(const fs::path &root)
{
    std::error_code status;
    const auto root_info = fs::status(root, status);
    if (status == std::errc::no_such_file_or_directory)
    {
        return Result<std::optional<Repository>>::success();
    }

    if (status)
    {
        return Result<std::optional<Repository>>::failure(
            metadata_error("Cannot inspect Git workspace", status));
    }

    if (!fs::is_directory(root_info))
    {
        return Result<std::optional<Repository>>::failure(
            {ErrorCode::IoFailure, "Git workspace is not a directory"});
    }

    auto git = root / ".git";
    const auto info = fs::status(git, status);
    if (status == std::errc::no_such_file_or_directory)
    {
        return Result<std::optional<Repository>>::success();
    }

    if (status)
    {
        return Result<std::optional<Repository>>::failure(
            metadata_error("Cannot inspect Git metadata", status));
    }

    constexpr auto prefix = "gitdir: "sv;
    if (fs::is_regular_file(info))
    {
        auto link = read_line(git);
        if (auto *error = link.error_if())
        {
            return Result<std::optional<Repository>>::failure(std::move(*error));
        }

        const auto &line = *link.value_if();
        if (!line || !line->starts_with(prefix) || line->size() == prefix.size())
        {
            return Result<std::optional<Repository>>::success();
        }

        auto target = platform::path_from_utf8(std::string_view(*line).substr(prefix.size()));
        if (auto *error = target.error_if())
        {
            return Result<std::optional<Repository>>::failure(std::move(*error));
        }

        git = root / *target.value_if();
    }

    return repository_common(git);
}

Result<std::optional<std::string>> git_head_revision(const fs::path &root)
{
    auto repository = git_detail::repository(root);
    if (auto *error = repository.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    if (!*repository.value_if())
    {
        return Result<std::optional<std::string>>::success();
    }

    const auto &[git, common] = **repository.value_if();
    auto head = read_line(git / "HEAD");
    if (auto *error = head.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    const auto &line = *head.value_if();
    if (!line)
    {
        return Result<std::optional<std::string>>::success();
    }

    if (is_git_object_id(*line))
    {
        return head;
    }

    constexpr auto ref = "ref: "sv;
    if (!line->starts_with("ref: refs/") || line->find_first_of("\\: \t", ref.size()) != line->npos)
    {
        return Result<std::optional<std::string>>::success();
    }

    const auto name = std::string_view(*line).substr(ref.size());
    auto relative = platform::path_from_utf8(name);
    if (auto *error = relative.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    if (std::ranges::find(*relative.value_if(), fs::path("..")) != relative.value_if()->end())
    {
        return Result<std::optional<std::string>>::success();
    }

    auto loose = read_line(common / *relative.value_if());
    if (!loose || *loose.value_if())
    {
        if (loose && !is_git_object_id(**loose.value_if()))
        {
            return Result<std::optional<std::string>>::success();
        }

        return loose;
    }

    return packed_revision(common / "packed-refs", name);
}

Result<std::optional<fs::path>> git_project_root(const fs::path &descriptor)
{
    std::error_code status;
    auto project = fs::canonical(descriptor, status);
    if (status)
    {
        return Result<std::optional<fs::path>>::failure(
            git_detail::metadata_error("Cannot resolve Git project descriptor", status));
    }

    for (auto directory = project.parent_path(); !directory.empty(); directory = directory.parent_path())
    {
        auto present = git_detail::entry_exists(directory / ".git");
        if (auto *error = present.error_if())
        {
            return Result<std::optional<fs::path>>::failure(std::move(*error));
        }

        if (*present.value_if())
        {
            return Result<std::optional<fs::path>>::success(std::move(directory));
        }

        if (directory == directory.root_path())
        {
            break;
        }
    }

    return Result<std::optional<fs::path>>::success();
}
} // namespace dh::source_control
