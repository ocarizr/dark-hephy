#include "provider_detail.hpp"
#include <result/throwing_boundary.hpp>

namespace dh::source_control
{
namespace fs = std::filesystem;

using namespace detail;

namespace
{
constexpr auto import_schema = "darkhephy-engine-import-v1";
constexpr auto multi_change_import_schema = "darkhephy-engine-import-v2";

struct ImportManifest
{
    std::string bytes;
    std::string sha256;
};

ImportManifest load_import(const Client &client)
{
    const auto path = external_file(client.root, setting("DARKHEPHY_P4_IMPORT"));
    const auto pinned = setting("DARKHEPHY_P4_IMPORT_SHA256");
    const auto size = fs::file_size(path);
    if (!digest(pinned) || size == 0 || size >= inventory_limit)
    {
        fail("Perforce engine import evidence requires an operator-pinned SHA-256 and a bounded manifest");
    }

    std::ifstream file(path, std::ios::binary);
    std::string bytes(static_cast<size_t>(size), '\0');
    if (!file.read(bytes.data(), static_cast<std::streamsize>(size)) || file.peek() != EOF ||
        artifacts::sha256(bytes) != pinned)
    {
        fail("Perforce engine import manifest does not match the operator pin");
    }

    return {std::move(bytes), std::string(pinned)};
}

bool read_import_header(std::istream &lines, GitRevisionView expected_engine, std::string_view port,
                        std::string_view depot, std::int64_t change)
{
    std::string line;
    const auto require = [&](std::string_view value) {
        if (!std::getline(lines, line) || line != value)
        {
            fail("Perforce engine import manifest does not match the selected source");
        }
    };
    std::getline(lines, line);
    const bool multi_change = line == multi_change_import_schema;
    if (!multi_change && line != import_schema)
    {
        fail("Unsupported Perforce engine import manifest");
    }

    require(expected_engine.hex);
    require(port);
    require(depot);
    require(std::to_string(change));
    return multi_change;
}

struct ImportRow
{
    std::string_view relative;
    std::string_view hash;
    bool executable;
    std::int64_t submitted_at;
};

ImportRow read_import_row(std::string_view line, bool multi_change, std::int64_t change)
{
    const auto tab = line.find('\t');
    const auto hash = line.substr(0, tab);
    if (tab == line.npos || !digest(hash) || line.size() <= tab + 3 || line[tab + 2] != '\t' ||
        (line[tab + 1] != 'x' && line[tab + 1] != '-'))
    {
        fail("Invalid Perforce engine import manifest row");
    }

    auto relative = line.substr(tab + 3);
    auto submitted_at = change;
    if (multi_change)
    {
        const auto separator = relative.find('\t');
        if (separator == relative.npos)
        {
            fail("Missing Perforce engine import file changelist");
        }

        submitted_at = number(relative.substr(0, separator));
        if (submitted_at <= 0 || submitted_at > change)
        {
            fail("Perforce engine import file changelist is outside the attested snapshot");
        }

        relative.remove_prefix(separator + 1);
    }

    return {relative, hash, line[tab + 1] == 'x', submitted_at};
}

void check_import(const ImportManifest &manifest, const Client &client, const fs::path &root,
                  const Scope &engine, const Revisions &have, std::int64_t change,
                  GitRevisionView expected_engine, const fs::path &work = {},
                  const std::function<void()> &checkpoint = {})
{
    std::istringstream lines(manifest.bytes);
    const bool multi_change = read_import_header(lines, expected_engine, client.port, engine.depot, change);
    std::string line;
    constexpr auto mismatch =
        "Perforce engine import file inventory, revision or local content differs from attested evidence";
    std::string previous;
    size_t count = 0;
    while (std::getline(lines, line))
    {
        const auto [relative, hash, executable, submitted_at] = read_import_row(line, multi_change, change);
        const auto entry = have.find(engine.depot + std::string(relative));
        const auto local = root / "Engine" / from_utf8(relative);
        if (relative.empty() || invalid_utf8(relative) || relative <= previous || entry == have.end() ||
            entry->second.change != submitted_at || entry->second.number != 1 ||
            entry->second.type != (executable ? "binary+x" : "binary") ||
            !artifacts::contains_physical_path(root / "Engine", fs::canonical(local)))
        {
            fail(mismatch);
        }

        const auto target = work / "Engine" / from_utf8(relative);
        if (!work.empty())
        {
            fs::create_directories(target.parent_path());
            fs::copy_file(local, target);
        }

        const auto bytes = artifacts::measure(work.empty() ? local : target, checkpoint);
        if (bytes.sha256 != hash)
        {
            fail(mismatch);
        }

        previous = relative;
        ++count;
    }

    if (count != have.size())
    {
        fail("Perforce engine import manifest does not cover the complete synced Engine tree");
    }
}

std::int64_t verified_ugs_change(const Client &client, const fs::path &root, const Scope &stream,
                                 const Revisions &have, const std::vector<std::string> &compare,
                                 const Snapshot &project)
{
    const auto bound = setting("DARKHEPHY_P4_UGS_CHANGE");
    const auto change = bound.empty() ? latest_have(have) : number(bound);
    const auto latest = client.one(
        {"changes", "-s", "submitted", "-m", "1", stream.depot + "...@1," + std::to_string(change)},
        {"change", "status"});
    if (field(latest, "status") != "submitted" || number(field(latest, "change")) != change ||
        (project.change && *project.change > change) || have != submitted(client, stream, change) ||
        dirty(client, stream, compare))
    {
        fail("UGS requires a complete, clean submitted stream snapshot");
    }

    for (const auto &[path, revision] : have)
    {
        static_cast<void>(revision);
        const auto relative = from_utf8(std::string_view(path).substr(stream.depot.size()));
        if (_wcsicmp(relative.filename().c_str(), L"UnrealGameSync.ini") == 0 &&
            has_unsupported_ugs_settings(root / relative))
        {
            fail("UGS editor bundles require default code classification and code-based versioning");
        }
    }

    return change;
}

Revisions ugs_engine_files(const Client &client, const fs::path &root, const Scope &engine_scope,
                           const Revisions &have)
{
    client.check_mapping(root / "Engine/Build/Build.version");
    const auto first = have.lower_bound(engine_scope.depot);
    const auto last = std::find_if_not(
        first, have.end(), [&](const auto &entry) { return entry.first.starts_with(engine_scope.depot); });
    Revisions engine_have(first, last);
    if (engine_have.empty())
    {
        fail("UGS requires the complete pinned Engine import");
    }

    return engine_have;
}

bool valid_ugs_workspace(const Client &client, const fs::path &root, const fs::path &work)
{
    return fs::equivalent(root, client.root) &&
           (work.empty() || (!dh::legacy::value_or_throw(in_workspace(work)) && fs::create_directory(work)));
}

constexpr std::string_view ugs_programs = "Engine/Source/Programs/UnrealGameSync";

std::string materialize_ugs_overlay(const fs::path &app_root, const Scope &app, const Revisions &files,
                                    const fs::path &work, const std::function<void()> &checkpoint)
{
    std::string approved;
    const auto pin = setting("DARKHEPHY_P4_UGS_SOURCE_SHA256");
    if (!digest(pin))
    {
        fail("Studio UGS source requires an operator-pinned overlay digest");
    }

    for (const auto &[path, revision] : files)
    {
        const auto relative = std::string_view(path).substr(app.depot.size());
        const auto local = app_root / from_utf8(relative);
        if (!unambiguous_relative_path(relative) ||
            (revision.type != "binary" && revision.type != "binary+x") ||
            !artifacts::contains_physical_path(app_root, fs::canonical(local)))
        {
            fail("Studio UGS overlay must contain byte-preserving files inside its approved root");
        }

        const auto file = artifacts::measure(local, checkpoint);
        if (!work.empty())
        {
            const auto target = work / from_utf8(ugs_programs) / from_utf8(relative);
            fs::create_directories(target.parent_path());
            if (fs::exists(target))
            {
                fs::permissions(target, fs::perms::owner_write, fs::perm_options::add);
                fs::remove(target);
            }

            if (artifacts::copy_verified_file(local, target, checkpoint) != file)
            {
                fail("Studio UGS overlay changed during materialization");
            }
        }

        approved += file.sha256 + '\t' + std::string(relative) + '\n';
    }

    if (artifacts::sha256(approved) != pin)
    {
        fail("Studio UGS overlay does not match the operator pin");
    }

    return approved;
}

Result<void> verify_editor_binding(const fs::path &client_root, const fs::path &root, const fs::path &project)
{
    std::error_code status;
    const auto same = fs::equivalent(client_root, root, status);
    auto workspace = in_workspace(project);
    if (status || !workspace)
    {
        return Result<void>::failure(
            {ErrorCode::IoFailure, "Cannot verify the Perforce stream for a UGS editor bundle"});
    }

    if (!same || !*workspace.value_if())
    {
        return Result<void>::failure(
            {ErrorCode::DependencyFailure,
             "UGS requires the engine and project in one verified Perforce stream root"});
    }

    return Result<void>::success();
}

Result<std::string> ugs_build_input_digest(const Revisions &have)
{
    std::string inputs;
    for (const auto &[path, revision] : have)
    {
        auto local = platform::path_from_utf8(path);
        if (auto *error = local.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        const auto extension = local.value_if()->extension().wstring();
        const bool asset =
            _wcsicmp(extension.c_str(), L".uasset") == 0 || _wcsicmp(extension.c_str(), L".umap") == 0;
        const bool config = _wcsicmp(local.value_if()->filename().c_str(), L"UnrealGameSync.ini") == 0;
        if (!asset && !config)
        {
            inputs += path + '\t' + std::to_string(revision.number) + '\n';
        }
    }

    return Result<std::string>::success(artifacts::sha256(inputs));
}
} // namespace

Result<std::optional<EngineImport>> inspect_perforce_engine(const fs::path &root,
                                                            GitRevisionView expected_engine)
{
    try
    {
        auto workspace = in_workspace(root);
        if (auto *error = workspace.error_if())
        {
            return Result<std::optional<EngineImport>>::failure(std::move(*error));
        }

        if (!*workspace.value_if())
        {
            return Result<std::optional<EngineImport>>::failure(
                {ErrorCode::InvalidInput, "Engine is outside the operator-selected Perforce root"});
        }

        const Client client;
        const auto manifest = load_import(client);
        client.check_mapping(root / "Engine/Build/Build.version");
        const auto engine = scope(client, root / "Engine");
        require_read_scope(client, engine);
        const auto have = synced(client, engine);
        const auto change = latest_have(have);
        const auto evidence =
            qualify_snapshot(have, submitted(client, engine, change), change, {}, dirty(client, engine));
        if (evidence.state != State::Verified)
        {
            return Result<std::optional<EngineImport>>::failure(
                {ErrorCode::DependencyFailure,
                 "Perforce engine requires a complete, clean submitted Engine snapshot"});
        }

        check_import(manifest, client, root, engine, have, change, expected_engine);
        if (synced(client, engine) != have || dirty(client, engine))
        {
            return Result<std::optional<EngineImport>>::failure(
                {ErrorCode::DependencyFailure, "Perforce engine snapshot changed during attestation"});
        }

        return Result<std::optional<EngineImport>>::success(
            EngineImport{std::string(expected_engine.hex), change, manifest.sha256});
    }
    catch (const EvidenceError &error)
    {
        return Result<std::optional<EngineImport>>::failure({ErrorCode::DependencyFailure, error.what()});
    }
    catch (const std::runtime_error &)
    {
        return Result<std::optional<EngineImport>>::failure(
            {ErrorCode::DependencyFailure, "Perforce engine source is unverified. Check the clean sync and "
                                           "external pinned import evidence"});
    }
    catch (const std::logic_error &)
    {
        return Result<std::optional<EngineImport>>::failure(
            {ErrorCode::DependencyFailure, "Perforce engine source is unverified. Check the clean sync and "
                                           "external pinned import evidence"});
    }
}

Result<EditorSource> inspect_ugs_source(const fs::path &project, const fs::path &root,
                                        GitRevisionView expected_engine)
{
    try
    {
        const Client client;
        auto binding = verify_editor_binding(client.root, root, project);
        if (auto *error = binding.error_if())
        {
            return Result<EditorSource>::failure(std::move(*error));
        }

        const auto stream = scope(client, root);
        require_read_scope(client, stream);
        const auto have = synced(client, stream);
        if (have.empty())
        {
            return Result<EditorSource>::failure(
                {ErrorCode::DependencyFailure, "UGS requires a complete synced stream"});
        }

        const auto project_evidence = inspect_perforce_project(project);
        if (project_evidence.state != State::Verified)
        {
            return Result<EditorSource>::failure(
                {ErrorCode::DependencyFailure, "UGS requires a verified synced project"});
        }

        const auto engine_scope = scope(client, root / "Engine");
        const auto compare = non_engine_comparisons(stream, engine_scope, have);
        const auto change = verified_ugs_change(client, root, stream, have, compare, project_evidence);

        const auto engine_have = ugs_engine_files(client, root, engine_scope, have);
        const auto engine_change = latest_have(engine_have);
        const auto manifest = load_import(client);
        const EngineImport engine{std::string(expected_engine.hex), engine_change, manifest.sha256};
        const auto code = code_change(client, stream, change);
        if (!code || *code > change || *code <= 0 || synced(client, stream) != have ||
            dirty(client, stream, compare))
        {
            return Result<EditorSource>::failure(
                {ErrorCode::DependencyFailure,
                 "UGS stream or engine identity is incomplete or changed during inspection"});
        }

        check_import(manifest, client, root, engine_scope, engine_have, engine_change, expected_engine);

        auto inputs = ugs_build_input_digest(have);
        if (auto *error = inputs.error_if())
        {
            return Result<EditorSource>::failure(std::move(*error));
        }

        return Result<EditorSource>::success(EditorSource{change, *code, client.stream, project_evidence,
                                                          engine, std::move(*inputs.value_if())});
    }
    catch (const EvidenceError &error)
    {
        return Result<EditorSource>::failure({ErrorCode::DependencyFailure, error.what()});
    }
    catch (const std::runtime_error &)
    {
        return Result<EditorSource>::failure(
            {ErrorCode::DependencyFailure, "Cannot verify the Perforce stream for a UGS editor bundle"});
    }
    catch (const std::logic_error &)
    {
        return Result<EditorSource>::failure(
            {ErrorCode::DependencyFailure, "Cannot verify the Perforce stream for a UGS editor bundle"});
    }
}

UgsApplicationSource materialize_ugs_application([[maybe_unused]] const fs::path &root,
                                                 [[maybe_unused]] GitRevisionView expected_engine,
                                                 [[maybe_unused]] const fs::path &work,
                                                 [[maybe_unused]] const std::function<void()> &checkpoint)
{
    const Client client;
    if (!valid_ugs_workspace(client, root, work))
    {
        fail("UGS application requires its pinned Perforce root and fresh external scratch");
    }

    const auto selected = setting("DARKHEPHY_P4_UGS_SOURCE");
    const bool stock = selected == "stock";
    if (!stock && (!valid_component(selected) || _stricmp(std::string(selected).c_str(), "Engine") == 0))
    {
        fail("Select stock or a reviewed top-level studio UGS overlay");
    }

    const auto engine = scope(client, root / "Engine");
    require_read_scope(client, engine);
    const auto have = synced(client, engine);
    const auto engine_change = latest_have(have);
    if (have != submitted(client, engine, engine_change) || dirty(client, engine, {}))
    {
        fail("UGS application requires a clean, complete pinned Engine import");
    }

    const auto manifest = load_import(client);
    check_import(manifest, client, root, engine, have, engine_change, expected_engine, work, checkpoint);
    const auto app_root = root / from_utf8(stock ? ugs_programs : selected);
    const auto app = scope(client, app_root);
    require_read_scope(client, app);
    const auto files = synced(client, app, !stock);
    const auto change =
        stock ? latest_have(files)
              : number(field(
                    client.one({"changes", "-s", "submitted", "-m", "1", app.depot + "..."}, {"change"}),
                    "change"));
    if (files != submitted(client, app, change, !stock) || dirty(client, app))
    {
        fail("UGS application source differs from its submitted snapshot");
    }

    const auto approved =
        stock ? std::string{} : materialize_ugs_overlay(app_root, app, files, work, checkpoint);
    if (synced(client, engine) != have || synced(client, app, !stock) != files || dirty(client, app))
    {
        fail("UGS application snapshot changed during materialization");
    }

    return {change, client.stream,
            artifacts::sha256(manifest.sha256 + approved + "win-x64/ReleaseAutoUpdate/v1"),
            artifacts::sha256(client.port + client.stream)};
}

} // namespace dh::source_control
