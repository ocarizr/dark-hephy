#include "provider_detail.hpp"
#include <platform_contracts/bounded_metadata.hpp>
#include <result/throwing_boundary.hpp>

namespace dh::source_control
{
namespace fs = std::filesystem;

namespace detail
{
constexpr std::string_view code_extensions[]{
    ".c", ".cc",  ".cpp", ".inl", ".m",        ".mm",      ".rc",  ".cs",           ".csproj",
    ".h", ".hpp", ".usf", ".ush", ".uproject", ".uplugin", ".sln", ".native.verse", ".verse"};

Revisions synced(const Client &client, const Scope &scope, bool allow_empty)
{
    const auto rows = client.read(
        {"fstat", "-Rh", "-T", "depotFile,haveRev,headRev,headChange,headType", scope.client + "...#have"},
        {"depotFile", "haveRev", "headRev", "headChange", "headType"}, allow_empty, inventory_limit);
    Revisions have;
    for (const auto &row : rows)
    {
        const auto path = field(row, "depotFile");
        const auto revision = number(field(row, "haveRev"));
        const auto change = number(field(row, "headChange"));
        if (!path.starts_with(scope.depot) || revision != number(field(row, "headRev")) ||
            field(row, "headType").empty() ||
            !have.emplace(path, Revision{revision, change, std::string(field(row, "headType"))}).second)
        {
            fail("Perforce have evidence is out of scope or ambiguous");
        }
    }

    return have;
}

Revisions submitted(const Client &client, const Scope &scope, std::int64_t change, bool allow_empty)
{
    const auto rows = client.read({"files", "-e", scope.depot + "...@" + std::to_string(change)},
                                  {"depotFile", "rev", "change", "type"}, allow_empty, inventory_limit);
    Revisions expected;
    for (const auto &row : rows)
    {
        const auto path = field(row, "depotFile");
        if (!path.starts_with(scope.depot) || field(row, "type").empty() ||
            !expected
                 .emplace(path, Revision{number(field(row, "rev")), number(field(row, "change")),
                                         std::string(field(row, "type"))})
                 .second)
        {
            fail("Perforce returned inconsistent submitted file evidence");
        }
    }

    return expected;
}

bool dirty(const Client &client, const Scope &scope, const std::vector<std::string> &compare)
{
    const auto path = scope.client + "...";
    if (!client.read({"opened", path}, {"depotFile"}, true).empty() ||
        !client
             .read({"reconcile", "-n", "-a", "-I", path}, {"depotFile", "clientFile"}, true, inventory_limit)
             .empty())
    {
        return true;
    }

    if (compare.empty())
    {
        return false;
    }

    std::vector<std::string> args{"diff", "-se"};
    args.insert(args.end(), compare.begin(), compare.end());
    if (!client.read(args, {"depotFile", "clientFile"}, true, inventory_limit).empty())
    {
        return true;
    }

    args[1] = "-sd";
    return !client.read(args, {"depotFile", "clientFile"}, true, inventory_limit).empty();
}

bool dirty(const Client &client, const Scope &scope)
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

std::optional<std::int64_t> code_change(const Client &client, const Scope &scope, std::int64_t change)
{
    std::vector<std::string> args{"changes", "-s", "submitted", "-m", "1"};
    const auto range = "@1," + std::to_string(change);
    for (const auto extension : code_extensions)
    {
        args.push_back(scope.depot + "..." + std::string(extension) + range);
    }

    std::optional<std::int64_t> latest;
    for (const auto &row : client.read(args, {"change", "status"}, true))
    {
        if (field(row, "status") != "submitted")
        {
            fail("Perforce returned an unsubmitted code change");
        }

        latest = std::max(latest.value_or(0), number(field(row, "change")));
    }

    return latest;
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

bool has_unsupported_ugs_settings(const fs::path &path)
{
    const auto metadata = platform::read_metadata(path);
    if (!metadata)
    {
        fail("Cannot verify UnrealGameSync configuration");
    }

    const auto &text = *metadata.value_if();
    if (text.size() > small_output_limit || invalid_utf8(text) || text.find('\0') != text.npos)
    {
        fail("Cannot verify UnrealGameSync configuration");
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
            return true;
        }

        if (_stricmp(key.c_str(), "VersionToLastCodeChange") == 0)
        {
            auto value = line.substr(equals + 1);
            std::erase_if(value, [](char character) {
                return character == ' ' || character == '\t' || character == '\r';
            });
            if (value != "1" && _stricmp(value.c_str(), "true") != 0)
            {
                return true;
            }
        }
    }

    if (!file.eof())
    {
        fail("Cannot read UnrealGameSync configuration");
    }

    return false;
}

} // namespace detail

using namespace detail;

Snapshot inspect_perforce_project(const fs::path &project)
{
    try
    {
        if (!dh::legacy::value_or_throw(in_workspace(project)))
        {
            fail("Project is outside the operator-selected Perforce root");
        }

        const Client client;
        client.check_mapping(project);
        const auto project_scope = scope(client, project.parent_path());
        require_read_scope(client, project_scope);
        const auto have = synced(client, project_scope);
        if (!have.contains(client.stream + "/" + client.relative(project)))
        {
            fail("Project descriptor is absent from the Perforce have list");
        }

        const auto change_setting = setting("DARKHEPHY_P4_PROJECT_CHANGE");
        const auto change = change_setting.empty() ? latest_have(have) : number(change_setting);
        if (!change_setting.empty())
        {
            const auto relevant = client.one({"changes", "-s", "submitted", "-m", "1",
                                              project_scope.depot + "...@1," + std::to_string(change)},
                                             {"change", "status"});
            if (field(relevant, "status") != "submitted" || number(field(relevant, "change")) != change)
            {
                fail("Operator changelist did not submit source in the selected Perforce project scope");
            }
        }

        const auto expected = submitted(client, project_scope, change);
        const bool customized_ugs = ugs_configuration(have);
        const auto code = customized_ugs ? std::nullopt : code_change(client, project_scope, change);
        const auto modified = dirty(client, project_scope);
        if (synced(client, project_scope) != have)
        {
            fail("Perforce have list changed during inspection");
        }

        auto result = qualify_snapshot(have, expected, change, code, modified);
        if (result.state == State::Verified && customized_ugs)
        {
            result.diagnostic =
                "Project declares UnrealGameSync configuration. Code changelist is unverified";
        }

        return result;
    }
    catch (const fs::filesystem_error &)
    {
        return {.diagnostic = "Cannot verify Perforce workspace paths"};
    }
    catch (const EvidenceError &error)
    {
        return {.diagnostic = error.what()};
    }
    catch (const std::exception &)
    {
        return {.diagnostic = "Perforce returned incomplete client or file evidence"};
    }
}

} // namespace dh::source_control
