#include "provider_detail.hpp"
#include <platform_contracts/bounded_metadata.hpp>

namespace dh::source_control
{
namespace fs = std::filesystem;

namespace detail
{
constexpr std::string_view code_extensions[]{
    ".c", ".cc",  ".cpp", ".inl", ".m",        ".mm",      ".rc",  ".cs",           ".csproj",
    ".h", ".hpp", ".usf", ".ush", ".uproject", ".uplugin", ".sln", ".native.verse", ".verse"};

Result<Revisions> synced(const Client &client, const Scope &scope, bool allow_empty)
{
    auto rows_result = client.read(
        {"fstat", "-Rh", "-T", "depotFile,haveRev,headRev,headChange,headType", scope.client + "...#have"},
        {"depotFile", "haveRev", "headRev", "headChange", "headType"}, allow_empty, inventory_limit);
    if (auto *error = rows_result.error_if())
    {
        return Result<Revisions>::failure(std::move(*error));
    }

    const auto &rows = *rows_result.value_if();

    Revisions have;
    for (const auto &row : rows)
    {
        const auto path = field(row, "depotFile");
        auto revision_result = number(field(row, "haveRev"));
        if (auto *error = revision_result.error_if())
        {
            return Result<Revisions>::failure(std::move(*error));
        }

        const auto &revision = *revision_result.value_if();
        auto change_result = number(field(row, "headChange"));
        if (auto *error = change_result.error_if())
        {
            return Result<Revisions>::failure(std::move(*error));
        }

        const auto &change = *change_result.value_if();
        auto head_result = number(field(row, "headRev"));
        if (auto *error = head_result.error_if())
        {
            return Result<Revisions>::failure(std::move(*error));
        }

        const auto &head = *head_result.value_if();

        if (!path.starts_with(scope.depot) || revision != head || field(row, "headType").empty() ||
            !have.emplace(path, Revision{revision, change, std::string(field(row, "headType"))}).second)
        {
            return Result<Revisions>::failure(
                evidence_error("Perforce have evidence is out of scope or ambiguous"));
        }
    }

    return Result<Revisions>::success(std::move(have));
}

Result<Revisions> submitted(const Client &client, const Scope &scope, std::int64_t change, bool allow_empty)
{
    auto rows_result = client.read({"files", "-e", scope.depot + "...@" + std::to_string(change)},
                                   {"depotFile", "rev", "change", "type"}, allow_empty, inventory_limit);
    if (auto *error = rows_result.error_if())
    {
        return Result<Revisions>::failure(std::move(*error));
    }

    const auto &rows = *rows_result.value_if();

    Revisions expected;
    for (const auto &row : rows)
    {
        const auto path = field(row, "depotFile");
        auto rev_result = number(field(row, "rev"));
        if (auto *error = rev_result.error_if())
        {
            return Result<Revisions>::failure(std::move(*error));
        }

        const auto &rev = *rev_result.value_if();
        auto submitted_at_result = number(field(row, "change"));
        if (auto *error = submitted_at_result.error_if())
        {
            return Result<Revisions>::failure(std::move(*error));
        }

        const auto &submitted_at = *submitted_at_result.value_if();

        if (!path.starts_with(scope.depot) || field(row, "type").empty() ||
            !expected.emplace(path, Revision{rev, submitted_at, std::string(field(row, "type"))}).second)
        {
            return Result<Revisions>::failure(
                evidence_error("Perforce returned inconsistent submitted file evidence"));
        }
    }

    return Result<Revisions>::success(std::move(expected));
}

Result<bool> dirty(const Client &client, const Scope &scope, const std::vector<std::string> &compare)
{
    const auto path = scope.client + "...";
    auto opened_result = client.read({"opened", path}, {"depotFile"}, true);
    if (auto *error = opened_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &opened = *opened_result.value_if();

    if (!opened.empty())
    {
        return Result<bool>::success(true);
    }

    auto added_result = client.read({"reconcile", "-n", "-a", "-I", path}, {"depotFile", "clientFile"}, true,
                                    inventory_limit);
    if (auto *error = added_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &added = *added_result.value_if();

    if (!added.empty() || compare.empty())
    {
        return Result<bool>::success(!added.empty());
    }

    std::vector<std::string> args{"diff", "-se"};
    args.insert(args.end(), compare.begin(), compare.end());
    auto changed_result = client.read(args, {"depotFile", "clientFile"}, true, inventory_limit);
    if (auto *error = changed_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &changed = *changed_result.value_if();

    if (!changed.empty())
    {
        return Result<bool>::success(true);
    }

    args[1] = "-sd";
    auto missing_result = client.read(args, {"depotFile", "clientFile"}, true, inventory_limit);
    if (auto *error = missing_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &missing = *missing_result.value_if();

    return Result<bool>::success(!missing.empty());
}

Result<bool> dirty(const Client &client, const Scope &scope)
{
    return dirty(client, scope, {scope.client + "...#have"});
}

std::vector<std::string> non_engine_comparisons(const Scope &stream, const Scope &engine,
                                                const Revisions &have)
{
    std::set<std::string> paths;
    for (const auto &[name, _] : have)
    {
        if (name.starts_with(engine.depot))
        {
            continue;
        }

        const auto relative = std::string_view(name).substr(stream.depot.size());
        const auto separator = relative.find('/');
        const auto spec = separator == relative.npos ? std::string(relative)
                                                     : std::string(relative.substr(0, separator + 1)) + "...";
        paths.emplace(stream.client + spec + "#have");
    }

    return {paths.begin(), paths.end()};
}

Result<std::optional<std::int64_t>> code_change(const Client &client, const Scope &scope, std::int64_t change)
{
    std::vector<std::string> args{"changes", "-s", "submitted", "-m", "1"};
    const auto range = "@1," + std::to_string(change);
    for (const auto extension : code_extensions)
    {
        args.push_back(scope.depot + "..." + std::string(extension) + range);
    }

    std::optional<std::int64_t> latest;
    auto rows_result = client.read(args, {"change", "status"}, true);
    if (auto *error = rows_result.error_if())
    {
        return Result<std::optional<std::int64_t>>::failure(std::move(*error));
    }

    const auto &rows = *rows_result.value_if();
    for (const auto &row : rows)
    {
        if (field(row, "status") != "submitted")
        {
            return Result<std::optional<std::int64_t>>::failure(
                evidence_error("Perforce returned an unsubmitted code change"));
        }

        auto row_change_result = number(field(row, "change"));
        if (auto *error = row_change_result.error_if())
        {
            return Result<std::optional<std::int64_t>>::failure(std::move(*error));
        }

        const auto &row_change = *row_change_result.value_if();

        latest = std::max(latest.value_or(0), row_change);
    }

    return Result<std::optional<std::int64_t>>::success(latest);
}

std::int64_t latest_have(const Revisions &have)
{
    return std::ranges::max_element(have, {}, [](const auto &row) { return row.second.change; })
        ->second.change;
}

bool ugs_configuration(const Revisions &have)
{
    return std::ranges::any_of(have, [](const auto &row) {
        const auto slash = row.first.rfind('/');
        return _stricmp(row.first.c_str() + slash + 1, "UnrealGameSync.ini") == 0;
    });
}

// UE 5.9 classifies changes before the consumer applies its local version-file mode.

Result<bool> has_unsupported_ugs_settings(const fs::path &path)
{
    const auto metadata = platform::read_metadata(path);
    if (!metadata)
    {
        return Result<bool>::failure(evidence_error("Cannot verify UnrealGameSync configuration"));
    }

    const auto &text = *metadata.value_if();
    if (text.size() > small_output_limit || invalid_utf8(text) || text.find('\0') != text.npos)
    {
        return Result<bool>::failure(evidence_error("Cannot verify UnrealGameSync configuration"));
    }

    std::istringstream file(text);
    std::string line;
    while (std::getline(file, line))
    {
        const auto begin = line.find_first_not_of(" \t\r");
        const auto equals = line.find('=');
        if (begin == line.npos || line[begin] == ';' || equals == line.npos)
        {
            continue;
        }

        auto key = line.substr(begin, equals - begin);
        std::erase_if(
            key, [](char character) { return character == '+' || character == ' ' || character == '\t'; });
        if (_stricmp(key.c_str(), "CodeFilter") == 0 || _stricmp(key.c_str(), "UEFNFilter") == 0)
        {
            return Result<bool>::success(true);
        }

        if (_stricmp(key.c_str(), "VersionToLastCodeChange") == 0)
        {
            auto value = line.substr(equals + 1);
            std::erase_if(value, [](char character) {
                return character == ' ' || character == '\t' || character == '\r';
            });
            if (value != "1" && _stricmp(value.c_str(), "true") != 0)
            {
                return Result<bool>::success(true);
            }
        }
    }

    if (!file.eof())
    {
        return Result<bool>::failure(evidence_error("Cannot read UnrealGameSync configuration"));
    }

    return Result<bool>::success(false);
}

} // namespace detail

using namespace detail;

static Result<std::int64_t> project_submitted_change(const Client &client, const Scope &project_scope,
                                                     const Revisions &have)
{
    auto change_setting_result = setting("DARKHEPHY_P4_PROJECT_CHANGE");
    if (auto *error = change_setting_result.error_if())
    {
        return Result<std::int64_t>::failure(std::move(*error));
    }

    const auto &change_setting = *change_setting_result.value_if();
    auto change_result =
        change_setting.empty() ? Result<std::int64_t>::success(latest_have(have)) : number(change_setting);
    if (auto *error = change_result.error_if())
    {
        return Result<std::int64_t>::failure(std::move(*error));
    }

    const auto &change = *change_result.value_if();

    if (!change_setting.empty())
    {
        auto relevant_result = client.one({"changes", "-s", "submitted", "-m", "1",
                                           project_scope.depot + "...@1," + std::to_string(change)},
                                          {"change", "status"});
        if (auto *error = relevant_result.error_if())
        {
            return Result<std::int64_t>::failure(std::move(*error));
        }

        const auto &relevant = *relevant_result.value_if();
        auto submitted_change_result = number(field(relevant, "change"));
        if (auto *error = submitted_change_result.error_if())
        {
            return Result<std::int64_t>::failure(std::move(*error));
        }

        const auto &submitted_change = *submitted_change_result.value_if();

        if (field(relevant, "status") != "submitted" || submitted_change != change)
        {
            return Result<std::int64_t>::failure(evidence_error(
                "Operator changelist did not submit source in the selected Perforce project scope"));
        }
    }

    return change_result;
}

static Result<Snapshot> qualify_project(const Client &client, const Scope &project_scope,
                                        const Revisions &have)
{
    auto change_result = project_submitted_change(client, project_scope, have);
    if (auto *error = change_result.error_if())
    {
        return Result<Snapshot>::failure(std::move(*error));
    }

    const auto &change = *change_result.value_if();

    auto expected_result = submitted(client, project_scope, change);
    if (auto *error = expected_result.error_if())
    {
        return Result<Snapshot>::failure(std::move(*error));
    }

    const auto &expected = *expected_result.value_if();

    const bool customized_ugs = ugs_configuration(have);
    auto code_result = customized_ugs ? Result<std::optional<std::int64_t>>::success()
                                      : code_change(client, project_scope, change);
    if (auto *error = code_result.error_if())
    {
        return Result<Snapshot>::failure(std::move(*error));
    }

    const auto &code = *code_result.value_if();
    auto modified_result = dirty(client, project_scope);
    if (auto *error = modified_result.error_if())
    {
        return Result<Snapshot>::failure(std::move(*error));
    }

    const auto &modified = *modified_result.value_if();
    auto rechecked_result = synced(client, project_scope);
    if (auto *error = rechecked_result.error_if())
    {
        return Result<Snapshot>::failure(std::move(*error));
    }

    const auto &rechecked = *rechecked_result.value_if();

    if (rechecked != have)
    {
        return Result<Snapshot>::failure(evidence_error("Perforce have list changed during inspection"));
    }

    auto result = qualify_snapshot(have, expected, change, code, modified);
    if (result.state == State::Verified && customized_ugs)
    {
        result.diagnostic = "Project declares UnrealGameSync configuration. Code changelist is unverified";
    }

    return Result<Snapshot>::success(std::move(result));
}

static Result<Snapshot> project_snapshot(const fs::path &project)
{
    auto inside_result = in_workspace(project);
    if (auto *error = inside_result.error_if())
    {
        return Result<Snapshot>::failure(std::move(*error));
    }

    const auto &inside = *inside_result.value_if();

    if (!inside)
    {
        return Result<Snapshot>::failure(
            evidence_error("Project is outside the operator-selected Perforce root"));
    }

    auto client_result = connect();
    if (auto *error = client_result.error_if())
    {
        return Result<Snapshot>::failure(std::move(*error));
    }

    const auto &client = *client_result.value_if();
    auto mapping_result = client.check_mapping(project);
    if (auto *error = mapping_result.error_if())
    {
        return Result<Snapshot>::failure(std::move(*error));
    }

    auto project_scope_result = scope(client, project.parent_path());
    if (auto *error = project_scope_result.error_if())
    {
        return Result<Snapshot>::failure(std::move(*error));
    }

    const auto &project_scope = *project_scope_result.value_if();
    auto read_access_result = require_read_scope(client, project_scope);
    if (auto *error = read_access_result.error_if())
    {
        return Result<Snapshot>::failure(std::move(*error));
    }

    auto have_result = synced(client, project_scope);
    if (auto *error = have_result.error_if())
    {
        return Result<Snapshot>::failure(std::move(*error));
    }

    const auto &have = *have_result.value_if();
    auto relative_result = client.relative(project);
    if (auto *error = relative_result.error_if())
    {
        return Result<Snapshot>::failure(std::move(*error));
    }

    const auto &relative = *relative_result.value_if();

    if (!have.contains(client.stream + "/" + relative))
    {
        return Result<Snapshot>::failure(
            evidence_error("Project descriptor is absent from the Perforce have list"));
    }

    return qualify_project(client, project_scope, have);
}

Snapshot inspect_perforce_project(const fs::path &project)
{
    auto result = project_snapshot(project);
    if (auto *error = result.error_if())
    {
        return {.diagnostic = std::move(error->message)};
    }

    return std::move(*result.value_if());
}

} // namespace dh::source_control
