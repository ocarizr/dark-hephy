#include "provider_detail.hpp"

namespace dh::source_control
{
using namespace detail;

namespace detail
{
constexpr auto import_schema = "darkhephy-engine-import-v1";
constexpr auto multi_change_import_schema = "darkhephy-engine-import-v2";

Result<ImportManifest> load_import(const Client &client)
{
    auto configured_result = setting("DARKHEPHY_P4_IMPORT");
    if (auto *error = configured_result.error_if())
    {
        return Result<ImportManifest>::failure(std::move(*error));
    }

    const auto &configured = *configured_result.value_if();
    auto path_result = external_file(client.root, configured);
    if (auto *error = path_result.error_if())
    {
        return Result<ImportManifest>::failure(std::move(*error));
    }

    const auto &path = *path_result.value_if();
    auto pinned_result = setting("DARKHEPHY_P4_IMPORT_SHA256");
    if (auto *error = pinned_result.error_if())
    {
        return Result<ImportManifest>::failure(std::move(*error));
    }

    const auto &pinned = *pinned_result.value_if();

    std::error_code status;
    const auto size = fs::file_size(path, status);
    if (status)
    {
        return Result<ImportManifest>::failure(workspace_error());
    }

    if (!digest(pinned) || size == 0 || size >= inventory_limit)
    {
        return Result<ImportManifest>::failure(evidence_error(
            "Perforce engine import evidence requires an operator-pinned SHA-256 and a bounded manifest"));
    }

    std::ifstream file(path, std::ios::binary);
    std::string bytes(static_cast<size_t>(size), '\0');
    constexpr auto mismatch = "Perforce engine import manifest does not match the operator pin";
    if (!file.read(bytes.data(), static_cast<std::streamsize>(size)) || file.peek() != EOF || file.bad())
    {
        return Result<ImportManifest>::failure(evidence_error(mismatch));
    }

    auto hash_result = redact_artifact_failure(artifacts::sha256(bytes), mismatch);
    if (auto *error = hash_result.error_if())
    {
        return Result<ImportManifest>::failure(std::move(*error));
    }

    const auto &hash = *hash_result.value_if();

    if (hash != pinned)
    {
        return Result<ImportManifest>::failure(evidence_error(mismatch));
    }

    return Result<ImportManifest>::success(ImportManifest{std::move(bytes), pinned});
}

static Result<bool> read_import_header(std::istream &lines, GitRevisionView expected_engine,
                                       std::string_view port, std::string_view depot, std::int64_t change)
{
    std::string line;
    std::getline(lines, line);
    const bool multi_change = line == multi_change_import_schema;
    if (!multi_change && line != import_schema)
    {
        return Result<bool>::failure(evidence_error("Unsupported Perforce engine import manifest"));
    }

    const auto submitted_change = std::to_string(change);
    for (auto value : {expected_engine.hex, port, depot, std::string_view(submitted_change)})
    {
        if (!std::getline(lines, line) || line != value)
        {
            return Result<bool>::failure(
                evidence_error("Perforce engine import manifest does not match the selected source"));
        }
    }

    return Result<bool>::success(multi_change);
}

struct ImportRow
{
    std::string_view relative;
    std::string_view hash;
    bool executable;
    std::int64_t submitted_at;
};

static Result<ImportRow> read_import_row(std::string_view line, bool multi_change, std::int64_t change)
{
    const auto tab = line.find('\t');
    const auto hash = line.substr(0, tab);
    if (tab == line.npos || !digest(hash) || line.size() <= tab + 3 || line[tab + 2] != '\t' ||
        (line[tab + 1] != 'x' && line[tab + 1] != '-'))
    {
        return Result<ImportRow>::failure(evidence_error("Invalid Perforce engine import manifest row"));
    }

    auto relative = line.substr(tab + 3);
    auto submitted_at = change;
    if (multi_change)
    {
        const auto separator = relative.find('\t');
        if (separator == relative.npos)
        {
            return Result<ImportRow>::failure(
                evidence_error("Missing Perforce engine import file changelist"));
        }

        auto row_change_result = number(relative.substr(0, separator));
        if (auto *error = row_change_result.error_if())
        {
            return Result<ImportRow>::failure(std::move(*error));
        }

        const auto &row_change = *row_change_result.value_if();

        submitted_at = row_change;
        if (submitted_at <= 0 || submitted_at > change)
        {
            return Result<ImportRow>::failure(
                evidence_error("Perforce engine import file changelist is outside the attested snapshot"));
        }

        relative.remove_prefix(separator + 1);
    }

    return Result<ImportRow>::success(ImportRow{relative, hash, line[tab + 1] == 'x', submitted_at});
}

Result<bool> within_root(const fs::path &root, const fs::path &path)
{
    std::error_code status;
    const auto canonical = fs::canonical(path, status);
    if (status)
    {
        return Result<bool>::failure(workspace_error());
    }

    auto contains = artifacts::contains_physical_path(root, canonical);
    if (!contains)
    {
        return Result<bool>::failure(workspace_error());
    }

    return contains;
}

static Result<artifacts::FileEvidence> import_bytes(const fs::path &local, const fs::path &target,
                                                    const std::function<dh::Result<void>()> &checkpoint)
{
    if (!target.empty())
    {
        std::error_code status;
        fs::create_directories(target.parent_path(), status);
        if (!status)
        {
            fs::copy_file(local, target, status);
        }

        if (status)
        {
            return Result<artifacts::FileEvidence>::failure(
                {ErrorCode::IoFailure, "Cannot materialize the verified Perforce Engine tree"});
        }
    }

    return redact_artifact_failure(artifacts::measure(target.empty() ? local : target, checkpoint),
                                   "Cannot read verified Perforce Engine files");
}

static Result<void> verify_import_row(const ImportRow &row, std::string_view previous, const fs::path &root,
                                      const Scope &engine, const Revisions &have, const fs::path &work,
                                      const std::function<dh::Result<void>()> &checkpoint)
{
    constexpr auto mismatch =
        "Perforce engine import file inventory, revision or local content differs from attested evidence";
    const auto &[relative, hash, executable, submitted_at] = row;
    const auto entry = have.find(engine.depot + std::string(relative));
    if (relative.empty() || invalid_utf8(relative) || relative <= previous || entry == have.end() ||
        entry->second.change != submitted_at || entry->second.number != 1 ||
        entry->second.type != (executable ? "binary+x" : "binary"))
    {
        return Result<void>::failure(evidence_error(mismatch));
    }

    auto relative_path_result = platform::path_from_utf8(relative);
    if (auto *error = relative_path_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &relative_path = *relative_path_result.value_if();

    const auto local = root / "Engine" / relative_path;
    auto inside_result = within_root(root / "Engine", local);
    if (auto *error = inside_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &inside = *inside_result.value_if();

    if (!inside)
    {
        return Result<void>::failure(evidence_error(mismatch));
    }

    const auto target = work.empty() ? fs::path{} : work / "Engine" / relative_path;
    auto bytes_result = import_bytes(local, target, checkpoint);
    if (auto *error = bytes_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &bytes = *bytes_result.value_if();

    if (bytes.sha256 != hash)
    {
        return Result<void>::failure(evidence_error(mismatch));
    }

    return Result<void>::success();
}

Result<void> check_import(const ImportManifest &manifest, const Client &client, const fs::path &root,
                          const Scope &engine, const Revisions &have, std::int64_t change,
                          GitRevisionView expected_engine, const fs::path &work,
                          const std::function<dh::Result<void>()> &checkpoint)
{
    std::istringstream lines(manifest.bytes);
    auto multi_change_result = read_import_header(lines, expected_engine, client.port, engine.depot, change);
    if (auto *error = multi_change_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &multi_change = *multi_change_result.value_if();

    std::string line;
    std::string previous;
    size_t count = 0;
    while (std::getline(lines, line))
    {
        auto row_result = read_import_row(line, multi_change, change);
        if (auto *error = row_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &row = *row_result.value_if();
        auto verified = verify_import_row(row, previous, root, engine, have, work, checkpoint);
        if (!verified)
        {
            return verified;
        }

        previous = row.relative;
        ++count;
    }

    if (!lines.eof() || count != have.size())
    {
        return Result<void>::failure(
            evidence_error("Perforce engine import manifest does not cover the complete synced Engine tree"));
    }

    return Result<void>::success();
}

Result<bool> recheck_snapshot(const Client &client, const Scope &scope, const Revisions &have,
                              const std::vector<std::string> &compare, bool allow_empty,
                              std::optional<std::int64_t> expected_change)
{
    auto revisions_result = expected_change ? submitted(client, scope, *expected_change, allow_empty)
                                            : synced(client, scope, allow_empty);
    if (auto *error = revisions_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &revisions = *revisions_result.value_if();

    if (revisions != have)
    {
        return Result<bool>::success(false);
    }

    auto modified_result = dirty(client, scope, compare);
    if (auto *error = modified_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &modified = *modified_result.value_if();

    return Result<bool>::success(!modified);
}
} // namespace detail

Result<std::optional<EngineImport>> inspect_perforce_engine(const fs::path &root,
                                                            GitRevisionView expected_engine)
{
    auto workspace_result = in_workspace(root);
    if (auto *error = workspace_result.error_if())
    {
        return Result<std::optional<EngineImport>>::failure(std::move(*error));
    }

    if (!*workspace_result.value_if())
    {
        return Result<std::optional<EngineImport>>::failure(
            {ErrorCode::InvalidInput, "Engine is outside the operator-selected Perforce root"});
    }

    auto client_result = connect();
    if (auto *error = client_result.error_if())
    {
        return Result<std::optional<EngineImport>>::failure(std::move(*error));
    }

    const auto &client = *client_result.value_if();
    auto manifest_result = load_import(client);
    if (auto *error = manifest_result.error_if())
    {
        return Result<std::optional<EngineImport>>::failure(std::move(*error));
    }

    const auto &manifest = *manifest_result.value_if();
    if (auto mapping_result = client.check_mapping(root / "Engine/Build/Build.version");
        auto *error = mapping_result.error_if())
    {
        return Result<std::optional<EngineImport>>::failure(std::move(*error));
    }

    auto engine_result = scope(client, root / "Engine");
    if (auto *error = engine_result.error_if())
    {
        return Result<std::optional<EngineImport>>::failure(std::move(*error));
    }

    const auto &engine = *engine_result.value_if();
    if (auto access_result = require_read_scope(client, engine); auto *error = access_result.error_if())
    {
        return Result<std::optional<EngineImport>>::failure(std::move(*error));
    }

    auto have_result = synced(client, engine);
    if (auto *error = have_result.error_if())
    {
        return Result<std::optional<EngineImport>>::failure(std::move(*error));
    }

    const auto &have = *have_result.value_if();

    const auto change = latest_have(have);
    auto expected_result = submitted(client, engine, change);
    if (auto *error = expected_result.error_if())
    {
        return Result<std::optional<EngineImport>>::failure(std::move(*error));
    }

    const auto &expected = *expected_result.value_if();
    auto modified_result = dirty(client, engine);
    if (auto *error = modified_result.error_if())
    {
        return Result<std::optional<EngineImport>>::failure(std::move(*error));
    }

    const auto &modified = *modified_result.value_if();

    if (qualify_snapshot(have, expected, change, {}, modified).state != State::Verified)
    {
        return Result<std::optional<EngineImport>>::failure(
            evidence_error("Perforce engine requires a complete, clean submitted Engine snapshot"));
    }

    if (auto imported_result = check_import(manifest, client, root, engine, have, change, expected_engine);
        auto *error = imported_result.error_if())
    {
        return Result<std::optional<EngineImport>>::failure(std::move(*error));
    }

    auto unchanged_result = recheck_snapshot(client, engine, have, {engine.client + "...#have"});
    if (auto *error = unchanged_result.error_if())
    {
        return Result<std::optional<EngineImport>>::failure(std::move(*error));
    }

    const auto &unchanged = *unchanged_result.value_if();

    if (!unchanged)
    {
        return Result<std::optional<EngineImport>>::failure(
            evidence_error("Perforce engine snapshot changed during attestation"));
    }

    return Result<std::optional<EngineImport>>::success(
        EngineImport{std::string(expected_engine.hex), change, manifest.sha256});
}
} // namespace dh::source_control
