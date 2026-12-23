#include "provider_detail.hpp"

namespace dh::source_control
{
using namespace detail;

namespace
{
Result<void> check_ugs_configuration(const fs::path &root, const Scope &stream, const Revisions &have)
{
    for (const auto &[path, revision] : have)
    {
        static_cast<void>(revision);
        auto relative_result = platform::path_from_utf8(std::string_view(path).substr(stream.depot.size()));
        if (auto *error = relative_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &relative = *relative_result.value_if();

        if (_wcsicmp(relative.filename().c_str(), L"UnrealGameSync.ini") == 0)
        {
            auto unsupported_result = has_unsupported_ugs_settings(root / relative);
            if (auto *error = unsupported_result.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }

            const auto &unsupported = *unsupported_result.value_if();

            if (unsupported)
            {
                return Result<void>::failure(evidence_error(
                    "UGS editor bundles require default code classification and code-based versioning"));
            }
        }
    }

    return Result<void>::success();
}

Result<std::int64_t> verified_ugs_change(const Client &client, const fs::path &root, const Scope &stream,
                                         const Revisions &have, const std::vector<std::string> &compare,
                                         const Snapshot &project)
{
    auto bound_result = setting("DARKHEPHY_P4_UGS_CHANGE");
    if (auto *error = bound_result.error_if())
    {
        return Result<std::int64_t>::failure(std::move(*error));
    }

    const auto &bound = *bound_result.value_if();
    auto change_result = bound.empty() ? Result<std::int64_t>::success(latest_have(have)) : number(bound);
    if (auto *error = change_result.error_if())
    {
        return Result<std::int64_t>::failure(std::move(*error));
    }

    const auto &change = *change_result.value_if();
    auto latest_result = client.one(
        {"changes", "-s", "submitted", "-m", "1", stream.depot + "...@1," + std::to_string(change)},
        {"change", "status"});
    if (auto *error = latest_result.error_if())
    {
        return Result<std::int64_t>::failure(std::move(*error));
    }

    const auto &latest = *latest_result.value_if();
    auto reported_result = number(field(latest, "change"));
    if (auto *error = reported_result.error_if())
    {
        return Result<std::int64_t>::failure(std::move(*error));
    }

    const auto &reported = *reported_result.value_if();

    constexpr auto incomplete = "UGS requires a complete, clean submitted stream snapshot";
    if (field(latest, "status") != "submitted" || reported != change ||
        (project.change && *project.change > change))
    {
        return Result<std::int64_t>::failure(evidence_error(incomplete));
    }

    auto expected_result = submitted(client, stream, change);
    if (auto *error = expected_result.error_if())
    {
        return Result<std::int64_t>::failure(std::move(*error));
    }

    const auto &expected = *expected_result.value_if();

    if (have != expected)
    {
        return Result<std::int64_t>::failure(evidence_error(incomplete));
    }

    auto modified_result = dirty(client, stream, compare);
    if (auto *error = modified_result.error_if())
    {
        return Result<std::int64_t>::failure(std::move(*error));
    }

    const auto &modified = *modified_result.value_if();

    if (modified)
    {
        return Result<std::int64_t>::failure(evidence_error(incomplete));
    }

    auto configuration_result = check_ugs_configuration(root, stream, have);
    if (auto *error = configuration_result.error_if())
    {
        return Result<std::int64_t>::failure(std::move(*error));
    }

    return change_result;
}

Result<Revisions> ugs_engine_files(const Client &client, const fs::path &root, const Scope &engine_scope,
                                   const Revisions &have)
{
    auto mapping_result = client.check_mapping(root / "Engine/Build/Build.version");
    if (auto *error = mapping_result.error_if())
    {
        return Result<Revisions>::failure(std::move(*error));
    }

    const auto first = have.lower_bound(engine_scope.depot);
    const auto last = std::find_if_not(
        first, have.end(), [&](const auto &entry) { return entry.first.starts_with(engine_scope.depot); });
    Revisions engine_have(first, last);
    if (engine_have.empty())
    {
        return Result<Revisions>::failure(evidence_error("UGS requires the complete pinned Engine import"));
    }

    return Result<Revisions>::success(std::move(engine_have));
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

        const auto extension = local.value_if()->extension().native();
        const bool asset =
            _wcsicmp(extension.c_str(), L".uasset") == 0 || _wcsicmp(extension.c_str(), L".umap") == 0;
        const bool config = _wcsicmp(local.value_if()->filename().c_str(), L"UnrealGameSync.ini") == 0;
        if (!asset && !config)
        {
            inputs += path + '\t' + std::to_string(revision.number) + '\n';
        }
    }

    return inspect_artifact([&] { return artifacts::sha256(inputs); },
                            "Cannot verify the Perforce stream for a UGS editor bundle");
}

Result<EditorSource> qualify_editor_source(const Client &client, const fs::path &root, const Scope &stream,
                                           const Revisions &have, const Snapshot &project_evidence,
                                           GitRevisionView expected_engine)
{
    auto engine_scope_result = scope(client, root / "Engine");
    if (auto *error = engine_scope_result.error_if())
    {
        return Result<EditorSource>::failure(std::move(*error));
    }

    const auto &engine_scope = *engine_scope_result.value_if();

    const auto compare = non_engine_comparisons(stream, engine_scope, have);
    auto change_result = verified_ugs_change(client, root, stream, have, compare, project_evidence);
    if (auto *error = change_result.error_if())
    {
        return Result<EditorSource>::failure(std::move(*error));
    }

    const auto &change = *change_result.value_if();
    auto engine_have_result = ugs_engine_files(client, root, engine_scope, have);
    if (auto *error = engine_have_result.error_if())
    {
        return Result<EditorSource>::failure(std::move(*error));
    }

    const auto &engine_have = *engine_have_result.value_if();

    const auto engine_change = latest_have(engine_have);
    auto manifest_result = load_import(client);
    if (auto *error = manifest_result.error_if())
    {
        return Result<EditorSource>::failure(std::move(*error));
    }

    const auto &manifest = *manifest_result.value_if();
    auto code_result = code_change(client, stream, change);
    if (auto *error = code_result.error_if())
    {
        return Result<EditorSource>::failure(std::move(*error));
    }

    const auto &code = *code_result.value_if();

    constexpr auto incomplete = "UGS stream or engine identity is incomplete or changed during inspection";
    if (!code || *code > change || *code <= 0)
    {
        return Result<EditorSource>::failure(evidence_error(incomplete));
    }

    auto unchanged_result = recheck_snapshot(client, stream, have, compare);
    if (auto *error = unchanged_result.error_if())
    {
        return Result<EditorSource>::failure(std::move(*error));
    }

    const auto &unchanged = *unchanged_result.value_if();

    if (!unchanged)
    {
        return Result<EditorSource>::failure(evidence_error(incomplete));
    }

    auto verified_result =
        check_import(manifest, client, root, engine_scope, engine_have, engine_change, expected_engine);
    if (auto *error = verified_result.error_if())
    {
        return Result<EditorSource>::failure(std::move(*error));
    }

    auto inputs_result = ugs_build_input_digest(have);
    if (auto *error = inputs_result.error_if())
    {
        return Result<EditorSource>::failure(std::move(*error));
    }

    auto engine = EngineImport{std::string(expected_engine.hex), engine_change, manifest.sha256};
    return Result<EditorSource>::success(EditorSource{change, *code, client.stream, project_evidence,
                                                      std::move(engine),
                                                      std::move(*inputs_result.value_if())});
}

} // namespace

Result<EditorSource> inspect_ugs_source(const fs::path &project, const fs::path &root,
                                        GitRevisionView expected_engine)
{
    auto client_result = connect();
    if (auto *error = client_result.error_if())
    {
        return Result<EditorSource>::failure(std::move(*error));
    }

    const auto &client = *client_result.value_if();
    auto binding_result = verify_editor_binding(client.root, root, project);
    if (auto *error = binding_result.error_if())
    {
        return Result<EditorSource>::failure(std::move(*error));
    }

    auto stream_result = scope(client, root);
    if (auto *error = stream_result.error_if())
    {
        return Result<EditorSource>::failure(std::move(*error));
    }

    const auto &stream = *stream_result.value_if();
    auto access_result = require_read_scope(client, stream);
    if (auto *error = access_result.error_if())
    {
        return Result<EditorSource>::failure(std::move(*error));
    }

    auto have_result = synced(client, stream);
    if (auto *error = have_result.error_if())
    {
        return Result<EditorSource>::failure(std::move(*error));
    }

    const auto &have = *have_result.value_if();

    const auto project_evidence = inspect_perforce_project(project);
    if (project_evidence.state != State::Verified)
    {
        return Result<EditorSource>::failure(evidence_error("UGS requires a verified synced project"));
    }

    return qualify_editor_source(client, root, stream, have, project_evidence, expected_engine);
}
} // namespace dh::source_control
