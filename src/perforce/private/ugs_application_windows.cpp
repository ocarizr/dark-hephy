#include "provider_detail.hpp"

namespace dh::source_control
{
using namespace detail;

namespace
{
constexpr std::string_view ugs_programs = "Engine/Source/Programs/UnrealGameSync";

Result<bool> valid_ugs_workspace(const Client &client, const fs::path &root, const fs::path &work)
{
    std::error_code status;
    const bool same = fs::equivalent(root, client.root, status);
    if (status)
    {
        return Result<bool>::failure(workspace_error());
    }

    if (!same || work.empty())
    {
        return Result<bool>::success(same);
    }

    auto inside_result = in_workspace(work);
    if (auto *error = inside_result.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const auto &inside = *inside_result.value_if();

    const bool created = !inside && fs::create_directory(work, status);
    if (status)
    {
        return Result<bool>::failure({ErrorCode::IoFailure, "Cannot create private UGS source scratch"});
    }

    return Result<bool>::success(created);
}

Result<void> replace_overlay_file(const fs::path &local, const fs::path &target,
                                  const artifacts::FileEvidence &expected,
                                  const std::function<dh::Result<void>()> &checkpoint)
{
    std::error_code status;
    fs::create_directories(target.parent_path(), status);
    if (!status && fs::exists(target, status))
    {
        fs::permissions(target, fs::perms::owner_write, fs::perm_options::add, status);
        if (!status)
        {
            fs::remove(target, status);
        }
    }

    if (status)
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Cannot stage the verified studio UGS overlay"});
    }

    auto copied_result = redact_artifact_failure(artifacts::copy_verified_file(local, target, checkpoint),
                                                 "Cannot copy the verified studio UGS overlay");
    if (auto *error = copied_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &copied = *copied_result.value_if();

    if (copied != expected)
    {
        return Result<void>::failure(evidence_error("Studio UGS overlay changed during materialization"));
    }

    return Result<void>::success();
}

Result<std::string> materialize_ugs_overlay(const fs::path &app_root, const Scope &app,
                                            const Revisions &files, const fs::path &work,
                                            const std::function<dh::Result<void>()> &checkpoint)
{
    std::string approved;
    auto pin_result = setting("DARKHEPHY_P4_UGS_SOURCE_SHA256");
    if (auto *error = pin_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &pin = *pin_result.value_if();

    if (!digest(pin))
    {
        return Result<std::string>::failure(
            evidence_error("Studio UGS source requires an operator-pinned overlay digest"));
    }

    for (const auto &[path, revision] : files)
    {
        const auto relative = std::string_view(path).substr(app.depot.size());
        constexpr auto invalid =
            "Studio UGS overlay must contain byte-preserving files inside its approved root";
        if (!unambiguous_relative_path(relative) ||
            (revision.type != "binary" && revision.type != "binary+x"))
        {
            return Result<std::string>::failure(evidence_error(invalid));
        }

        auto relative_path_result = platform::path_from_utf8(relative);
        if (auto *error = relative_path_result.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        const auto &relative_path = *relative_path_result.value_if();

        const auto local = app_root / relative_path;
        auto inside_result = within_root(app_root, local);
        if (auto *error = inside_result.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        const auto &inside = *inside_result.value_if();

        if (!inside)
        {
            return Result<std::string>::failure(evidence_error(invalid));
        }

        auto file_result = redact_artifact_failure(artifacts::measure(local, checkpoint),
                                                   "Cannot measure the verified studio UGS overlay");
        if (auto *error = file_result.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        const auto &file = *file_result.value_if();

        if (!work.empty())
        {
            auto staged_result =
                replace_overlay_file(local, work / fs::path(ugs_programs) / relative_path, file, checkpoint);
            if (auto *error = staged_result.error_if())
            {
                return Result<std::string>::failure(std::move(*error));
            }
        }

        approved += file.sha256 + '\t' + std::string(relative) + '\n';
    }

    constexpr auto mismatch = "Studio UGS overlay does not match the operator pin";
    auto hash_result = redact_artifact_failure(artifacts::sha256(approved), mismatch);
    if (auto *error = hash_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &hash = *hash_result.value_if();

    if (hash != pin)
    {
        return Result<std::string>::failure(evidence_error(mismatch));
    }

    return Result<std::string>::success(std::move(approved));
}

Result<std::int64_t> application_change(const Client &client, const Scope &scope, const Revisions &files,
                                        bool stock)
{
    if (stock)
    {
        return Result<std::int64_t>::success(latest_have(files));
    }

    auto latest_result =
        client.one({"changes", "-s", "submitted", "-m", "1", scope.depot + "..."}, {"change"});
    if (auto *error = latest_result.error_if())
    {
        return Result<std::int64_t>::failure(std::move(*error));
    }

    const auto &latest = *latest_result.value_if();

    return number(field(latest, "change"));
}
} // namespace

struct ApplicationEngine
{
    Scope scope;
    Revisions have;
    std::string sha256;
};

static Result<ApplicationEngine> materialize_engine(const Client &client, const fs::path &root,
                                                    GitRevisionView revision, const fs::path &work,
                                                    const std::function<dh::Result<void>()> &checkpoint)
{
    auto engine_result = scope(client, root / "Engine");
    if (auto *error = engine_result.error_if())
    {
        return Result<ApplicationEngine>::failure(std::move(*error));
    }

    const auto &engine = *engine_result.value_if();
    auto engine_access_result = require_read_scope(client, engine);
    if (auto *error = engine_access_result.error_if())
    {
        return Result<ApplicationEngine>::failure(std::move(*error));
    }

    auto have_result = synced(client, engine);
    if (auto *error = have_result.error_if())
    {
        return Result<ApplicationEngine>::failure(std::move(*error));
    }

    const auto &have = *have_result.value_if();

    const auto engine_change = latest_have(have);
    auto complete_result = recheck_snapshot(client, engine, have, {}, false, engine_change);
    if (auto *error = complete_result.error_if())
    {
        return Result<ApplicationEngine>::failure(std::move(*error));
    }

    const auto &complete = *complete_result.value_if();

    if (!complete)
    {
        return Result<ApplicationEngine>::failure(
            evidence_error("UGS application requires a clean, complete pinned Engine import"));
    }

    auto manifest_result = load_import(client);
    if (auto *error = manifest_result.error_if())
    {
        return Result<ApplicationEngine>::failure(std::move(*error));
    }

    const auto &manifest = *manifest_result.value_if();
    auto verified_result =
        check_import(manifest, client, root, engine, have, engine_change, revision, work, checkpoint);
    if (auto *error = verified_result.error_if())
    {
        return Result<ApplicationEngine>::failure(std::move(*error));
    }

    return Result<ApplicationEngine>::success(ApplicationEngine{
        std::move(*engine_result.value_if()), std::move(*have_result.value_if()), manifest.sha256});
}

static Result<UgsApplicationSource> recheck_application(const Client &client, const ApplicationEngine &engine,
                                                        const Scope &app, const Revisions &files,
                                                        std::int64_t change, std::string_view approved,
                                                        const std::vector<std::string> &compare,
                                                        bool allow_empty)
{
    auto engine_after_result = synced(client, engine.scope);
    if (auto *error = engine_after_result.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    const auto &engine_after = *engine_after_result.value_if();

    constexpr auto changed = "UGS application snapshot changed during materialization";
    if (engine_after != engine.have)
    {
        return Result<UgsApplicationSource>::failure(evidence_error(changed));
    }

    auto app_after_result = recheck_snapshot(client, app, files, compare, allow_empty);
    if (auto *error = app_after_result.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    const auto &app_after = *app_after_result.value_if();

    if (!app_after)
    {
        return Result<UgsApplicationSource>::failure(evidence_error(changed));
    }

    constexpr auto unverifiable = "Cannot verify the UGS application source fingerprint";
    auto inputs = redact_artifact_failure(
        artifacts::sha256(engine.sha256 + std::string(approved) + "win-x64/ReleaseAutoUpdate/v1"),
        unverifiable);
    if (auto *error = inputs.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    auto channel = redact_artifact_failure(artifacts::sha256(client.port + client.stream), unverifiable);
    if (auto *error = channel.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    return Result<UgsApplicationSource>::success(UgsApplicationSource{
        change, client.stream, std::move(*inputs.value_if()), std::move(*channel.value_if())});
}

static Result<UgsApplicationSource> verify_application(const Client &client, const fs::path &root,
                                                       const fs::path &work,
                                                       const std::function<dh::Result<void>()> &checkpoint,
                                                       const ApplicationEngine &engine,
                                                       std::string_view selected, bool stock)
{
    auto app_path_result = platform::path_from_utf8(stock ? ugs_programs : selected);
    if (auto *error = app_path_result.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    const auto &app_path = *app_path_result.value_if();

    const auto app_root = root / app_path;
    auto app_result = scope(client, app_root);
    if (auto *error = app_result.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    const auto &app = *app_result.value_if();
    auto app_access_result = require_read_scope(client, app);
    if (auto *error = app_access_result.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    auto files_result = synced(client, app, !stock);
    if (auto *error = files_result.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    const auto &files = *files_result.value_if();
    auto change_result = application_change(client, app, files, stock);
    if (auto *error = change_result.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    const auto &change = *change_result.value_if();

    const auto compare = std::vector<std::string>{app.client + "...#have"};
    auto expected_result = recheck_snapshot(client, app, files, compare, !stock, change);
    if (auto *error = expected_result.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    const auto &expected = *expected_result.value_if();

    if (!expected)
    {
        return Result<UgsApplicationSource>::failure(
            evidence_error("UGS application source differs from its submitted snapshot"));
    }

    auto approved_result = stock ? Result<std::string>::success()
                                 : materialize_ugs_overlay(app_root, app, files, work, checkpoint);
    if (auto *error = approved_result.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    const auto &approved = *approved_result.value_if();
    return recheck_application(client, engine, app, files, change, approved, compare, !stock);
}

static Result<UgsApplicationSource> materialize_bound_source(
    const Client &client, const fs::path &root, GitRevisionView expected_engine, const fs::path &work,
    const std::function<dh::Result<void>()> &checkpoint)
{
    auto selected_result = setting("DARKHEPHY_P4_UGS_SOURCE");
    if (auto *error = selected_result.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    const auto &selected = *selected_result.value_if();

    const bool stock = selected == "stock";
    if (!stock && (!valid_component(selected) || _stricmp(selected.c_str(), "Engine") == 0))
    {
        return Result<UgsApplicationSource>::failure(
            evidence_error("Select stock or a reviewed top-level studio UGS overlay"));
    }

    auto engine_result = materialize_engine(client, root, expected_engine, work, checkpoint);
    if (auto *error = engine_result.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    const auto &engine = *engine_result.value_if();

    return verify_application(client, root, work, checkpoint, engine, selected, stock);
}

Result<UgsApplicationSource> materialize_ugs_application(const fs::path &root,
                                                         GitRevisionView expected_engine,
                                                         const fs::path &work,
                                                         const std::function<dh::Result<void>()> &checkpoint)
{
    auto client_result = connect();
    if (auto *error = client_result.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    const auto &client = *client_result.value_if();
    auto valid_result = valid_ugs_workspace(client, root, work);
    if (auto *error = valid_result.error_if())
    {
        return Result<UgsApplicationSource>::failure(std::move(*error));
    }

    const auto &valid = *valid_result.value_if();

    if (!valid)
    {
        return Result<UgsApplicationSource>::failure(
            evidence_error("UGS application requires its pinned Perforce root and fresh external scratch"));
    }

    auto materialized = materialize_bound_source(client, root, expected_engine, work, checkpoint);
    if (!work.empty())
    {
        if (auto *error = materialized.error_if())
        {
            std::error_code cleanup;
            fs::remove_all(work, cleanup);
            if (cleanup)
            {
                error->message += "; cannot remove incomplete UGS source scratch";
            }
        }
    }

    return materialized;
}

} // namespace dh::source_control
