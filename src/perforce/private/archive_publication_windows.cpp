#include "publication_detail.hpp"

namespace dh::source_control
{
namespace fs = std::filesystem;

using namespace detail;

namespace detail
{
std::string description(const ArchiveEvidence &evidence)
{
    const auto &v = evidence.version;
    const auto &file = evidence.file;
    return "[CL " + std::to_string(v.code_change) + "] " + std::string(marker) + " " +
           std::to_string(v.project_change.value_or(0)) + " " + v.channel_sha256 + " " + v.inputs_sha256 +
           " " + file.sha256 + " " + std::to_string(file.bytes);
}

Result<std::optional<ArchiveEvidence>> parse_archive_description(std::string_view desc)
{
    std::istringstream line{std::string(desc)};
    std::string cl, code, tag, project, channel, inputs, sha, size, extra;
    if (!(line >> cl >> code >> tag >> project >> channel >> inputs >> sha >> size) || line >> extra ||
        cl != "[CL" || !code.ends_with(']') || tag != marker || !digest(channel) || !digest(inputs) ||
        !digest(sha))
    {
        return Result<std::optional<ArchiveEvidence>>::success();
    }

    code.pop_back();
    auto code_change_result = number(code);
    if (auto *error = code_change_result.error_if())
    {
        return Result<std::optional<ArchiveEvidence>>::failure(std::move(*error));
    }

    const auto &code_change = *code_change_result.value_if();

    std::optional<std::int64_t> project_change;
    if (project != "0")
    {
        auto parsed_project_result = number(project);
        if (auto *error = parsed_project_result.error_if())
        {
            return Result<std::optional<ArchiveEvidence>>::failure(std::move(*error));
        }

        const auto &parsed_project = *parsed_project_result.value_if();

        project_change = parsed_project;
    }

    auto bytes_result = number(size);
    if (auto *error = bytes_result.error_if())
    {
        return Result<std::optional<ArchiveEvidence>>::failure(std::move(*error));
    }

    const auto &bytes = *bytes_result.value_if();

    return Result<std::optional<ArchiveEvidence>>::success(
        ArchiveEvidence{{code_change, project_change, std::move(channel), std::move(inputs)},
                        {static_cast<std::uint64_t>(bytes), std::move(sha)}});
}

} // namespace detail

namespace
{
Result<std::optional<Head>> archive_head(const Client &client, const std::string &path)
{
    auto rows_result = client.read({"fstat", "-T", "depotFile,headRev,headChange,headAction", path},
                                   {"depotFile", "headRev", "headChange", "headAction"}, true);
    if (auto *error = rows_result.error_if())
    {
        return Result<std::optional<Head>>::failure(std::move(*error));
    }

    const auto &rows = *rows_result.value_if();
    if (rows.empty())
    {
        return Result<std::optional<Head>>::success();
    }

    const auto &row = rows.front();
    if (rows.size() == 1 && field(row, "depotFile") == path && !row.contains("headRev") &&
        !row.contains("headChange") && !row.contains("headAction"))
    {
        // fstat also reports a mapped file opened for its first add.
        return Result<std::optional<Head>>::success();
    }

    const auto action = field(row, "headAction");
    if (rows.size() != 1 || field(row, "depotFile") != path || action == "delete" ||
        action == "move/delete" || action == "purge")
    {
        return Result<std::optional<Head>>::failure(
            evidence_error("Perforce ZIP HEAD is ambiguous, deleted or purged"));
    }

    auto revision_result = number(field(row, "headRev"));
    if (auto *error = revision_result.error_if())
    {
        return Result<std::optional<Head>>::failure(std::move(*error));
    }

    const auto &revision = *revision_result.value_if();
    auto change_result = number(field(row, "headChange"));
    if (auto *error = change_result.error_if())
    {
        return Result<std::optional<Head>>::failure(std::move(*error));
    }

    const auto &change = *change_result.value_if();

    return Result<std::optional<Head>>::success(Head{revision, change});
}

Result<std::optional<ArchiveEvidence>> committed(const Client &client, const std::string &path, Head head)
{
    auto row_result =
        client.one({"describe", "-s", std::to_string(head.change)},
                   {"change", "status", "user", "client", "desc", "depotFile0", "depotFile1", "rev0"});
    if (auto *error = row_result.error_if())
    {
        return Result<std::optional<ArchiveEvidence>>::failure(std::move(*error));
    }

    const auto &row = *row_result.value_if();

    if (field(row, "status") != "submitted" || field(row, "user") != client.user ||
        field(row, "client") != client.name || field(row, "depotFile0") != path || row.contains("depotFile1"))
    {
        return Result<std::optional<ArchiveEvidence>>::success();
    }

    auto change_result = number(field(row, "change"));
    if (auto *error = change_result.error_if())
    {
        return Result<std::optional<ArchiveEvidence>>::failure(std::move(*error));
    }

    const auto &change = *change_result.value_if();
    auto revision_result = number(field(row, "rev0"));
    if (auto *error = revision_result.error_if())
    {
        return Result<std::optional<ArchiveEvidence>>::failure(std::move(*error));
    }

    const auto &revision = *revision_result.value_if();

    if (change != head.change || revision != head.revision)
    {
        return Result<std::optional<ArchiveEvidence>>::success();
    }

    return parse_archive_description(field(row, "desc"));
}

Result<artifacts::FileEvidence> read_archive(const Client &client, const std::string &path, Head head,
                                             const fs::path &scratch,
                                             const std::function<dh::Result<void>()> &checkpoint)
{
    const auto copy = scratch / "readback.zip";
    auto destination_result = generic(copy);
    if (auto *error = destination_result.error_if())
    {
        return Result<artifacts::FileEvidence>::failure(std::move(*error));
    }

    const auto &destination = *destination_result.value_if();

    auto printed = client.write(
        {"print", "-q", "-o", destination, path + "#" + std::to_string(head.revision)}, archive_timeout_ms);
    if (auto *error = printed.error_if())
    {
        std::error_code cleanup;
        fs::remove(copy, cleanup);
        if (cleanup)
        {
            error->message += "; cannot remove incomplete Perforce readback";
        }

        return Result<artifacts::FileEvidence>::failure(std::move(*error));
    }

    auto file = redact_artifact_failure(artifacts::measure(copy, checkpoint),
                                        "Cannot verify Perforce archive readback");
    std::error_code cleanup;
    fs::remove(copy, cleanup);
    if (!cleanup)
    {
        return file;
    }

    if (auto *error = file.error_if())
    {
        error->message += "; cannot remove incomplete Perforce readback";
        return file;
    }

    return Result<artifacts::FileEvidence>::failure(
        {ErrorCode::IoFailure, "Cannot remove Perforce readback"});
}

std::string publication_receipt(const std::string &path, Head head, const ArchiveEvidence &evidence,
                                bool reused)
{
    const auto project = evidence.version.project_change;
    return "{\"schema\":1,\"provider\":\"perforce\",\"depot_path\":" + json_string(path) +
           ",\"revision\":" + std::to_string(head.revision) +
           ",\"submit_changelist\":" + std::to_string(head.change) +
           (project ? ",\"editor_code_changelist\":" : ",\"ugs_source_changelist\":") +
           std::to_string(evidence.version.code_change) +
           ",\"project_changelist\":" + (project ? std::to_string(*project) : "null") +
           ",\"channel_sha256\":" + json_string(evidence.version.channel_sha256) +
           ",\"inputs_sha256\":" + json_string(evidence.version.inputs_sha256) +
           ",\"sha256\":" + json_string(evidence.file.sha256) +
           ",\"bytes\":" + std::to_string(evidence.file.bytes) +
           ",\"reused\":" + (reused ? "true" : "false") + "}\n";
}

Result<std::unique_ptr<platform::ExclusiveFileLock>> lock_publisher(const fs::path &root)
{
    std::error_code error;
    auto lock = platform::ExclusiveFileLock::try_open(root / ".darkhephy-publisher.lock", error);
    if (!lock)
    {
        return Result<std::unique_ptr<platform::ExclusiveFileLock>>::failure(
            evidence_error("Perforce publisher client is already in use"));
    }

    return Result<std::unique_ptr<platform::ExclusiveFileLock>>::success(std::move(lock));
}

Result<void> verify_legacy_migration(const Client &client, Head head, const artifacts::FileEvidence &bytes,
                                     const artifacts::ArchiveVersion &version)
{
    const auto prefix = std::to_string(head.revision) + ":" + bytes.sha256 + ":";
    auto grant_result = setting("DARKHEPHY_P4_PUBLISH_MIGRATION");
    if (auto *error = grant_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &grant = *grant_result.value_if();
    if (!grant.starts_with(prefix))
    {
        return Result<void>::failure(evidence_error(
            "Legacy archive requires an exact revision and digest in the operator migration grant"));
    }

    const auto reviewed = grant.substr(prefix.size());
    if (reviewed == "placeholder" && version.project_change)
    {
        auto row_result = client.one({"describe", "-s", std::to_string(head.change)}, {"desc"});
        if (auto *error = row_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &row = *row_result.value_if();
        const auto description = field(row, "desc");
        if (description.starts_with("[CL") || description.find(marker) != std::string::npos)
        {
            return Result<void>::failure(
                evidence_error("A versioned Editor head cannot migrate as a placeholder"));
        }
    }
    else
    {
        auto earlier_result = number(reviewed);
        if (auto *error = earlier_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto &earlier = *earlier_result.value_if();

        if (version.code_change <= earlier)
        {
            return Result<void>::failure(
                evidence_error("Legacy archive migration requires a reviewed earlier code CL"));
        }
    }

    return Result<void>::success();
}

Result<std::optional<std::string>> verify_prior_archive(const Client &client, const std::string &path,
                                                        Head head, const artifacts::ArchiveVersion &version,
                                                        const fs::path &scratch,
                                                        const std::function<dh::Result<void>()> &checkpoint)
{
    auto prior_result = committed(client, path, head);
    if (auto *error = prior_result.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    const auto &prior = *prior_result.value_if();
    auto bytes_result = read_archive(client, path, head, scratch, checkpoint);
    if (auto *error = bytes_result.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    const auto &bytes = *bytes_result.value_if();
    if (prior)
    {
        if (bytes != prior->file)
        {
            return Result<std::optional<std::string>>::failure(
                evidence_error("Perforce readback differs from trusted submission evidence"));
        }

        auto decision_result = archive_decision(version, prior->version);
        if (auto *error = decision_result.error_if())
        {
            return Result<std::optional<std::string>>::failure(std::move(*error));
        }

        const auto &decision = *decision_result.value_if();
        if (decision == artifacts::EditorArchiveDecision::Reuse)
        {
            return Result<std::optional<std::string>>::success(publication_receipt(path, head, *prior, true));
        }
    }
    else
    {
        auto migration_result = verify_legacy_migration(client, head, bytes, version);
        if (auto *error = migration_result.error_if())
        {
            return Result<std::optional<std::string>>::failure(std::move(*error));
        }
    }

    return Result<std::optional<std::string>>::success();
}

} // namespace

static Result<std::string> submit_archive(const Client &client, const std::string &path,
                                          const std::optional<Head> &head, const PendingArchive &pending,
                                          const fs::path &scratch,
                                          const std::function<dh::Result<void>()> &checkpoint)
{
    auto current_result = archive_head(client, path);
    if (auto *error = current_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &current = *current_result.value_if();

    if (current != head)
    {
        return Result<std::string>::failure(
            evidence_error("Perforce ZIP HEAD changed while staging the submit"));
    }

    if (checkpoint)
    {
        auto ready = checkpoint();
        if (auto *error = ready.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }
    }

    // The client response can be lost after the server commits the change. Read the head once.
    auto submission = client.write({"submit", "-c", pending.change}, archive_timeout_ms);
    auto submitted_result = archive_head(client, path);
    if (auto *error = submitted_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &submitted = *submitted_result.value_if();
    if (!submitted || submitted == head)
    {
        constexpr auto reason =
            "Perforce submit did not advance the depot revision. Check the dedicated client before retrying.";
        if (auto *error = submission.error_if())
        {
            error->message += std::string("; ") + reason;
            return Result<std::string>::failure(std::move(*error));
        }

        return Result<std::string>::failure(evidence_error(reason));
    }

    auto confirmed_result = committed(client, path, *submitted);
    if (auto *error = confirmed_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &confirmed = *confirmed_result.value_if();

    if (confirmed != pending.evidence)
    {
        return Result<std::string>::failure(evidence_error(
            "Perforce submit advanced the head but its version evidence differs from this upload"));
    }

    auto bytes_result = read_archive(client, path, *submitted, scratch, checkpoint);
    if (auto *error = bytes_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &bytes = *bytes_result.value_if();

    if (bytes != pending.evidence.file)
    {
        return Result<std::string>::failure(
            evidence_error("Perforce submitted archive does not match the staged bytes"));
    }

    return Result<std::string>::success(publication_receipt(path, *submitted, pending.evidence, false));
}

static Result<void> prepare_scratch(const fs::path &archive, const artifacts::FileEvidence &expected,
                                    const fs::path &local, const fs::path &scratch,
                                    const std::function<dh::Result<void>()> &checkpoint)
{
    constexpr auto mismatch = "Perforce ZIP, mapped file or isolated scratch does not match the grant";
    if (archive.filename() != local.filename())
    {
        return Result<void>::failure(evidence_error(mismatch));
    }

    auto file_result = redact_artifact_failure(artifacts::measure(archive, checkpoint), mismatch);
    if (auto *error = file_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &file = *file_result.value_if();

    std::error_code status;
    if (file != expected || !fs::create_directory(scratch, status))
    {
        return Result<void>::failure(
            {status ? ErrorCode::IoFailure : ErrorCode::DependencyFailure, mismatch});
    }

    return Result<void>::success();
}

Result<std::string> detail::publish_bound_archive(const Client &client, const std::string &path,
                                                  const fs::path &archive, const ArchiveEvidence &evidence,
                                                  const fs::path &scratch,
                                                  const std::function<Result<void>()> &checkpoint)
{
    auto lock_result = lock_publisher(client.root);
    if (auto *error = lock_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &local = client.publication_file;
    auto scratch_ready_result = prepare_scratch(archive, evidence.file, local, scratch, checkpoint);
    if (auto *error = scratch_ready_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto head_result = archive_head(client, path);
    if (auto *error = head_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &head = *head_result.value_if();

    if (head)
    {
        auto reused_result = verify_prior_archive(client, path, *head, evidence.version, scratch, checkpoint);
        if (auto *error = reused_result.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        const auto &reused = *reused_result.value_if();

        if (reused)
        {
            return Result<std::string>::success(*reused);
        }
    }

    std::error_code status;
    fs::create_directories(local.parent_path(), status);
    if (status)
    {
        return Result<std::string>::failure(
            {ErrorCode::IoFailure, "Cannot prepare the mapped Perforce upload"});
    }

    auto pending_result = prepare_submit(client, path, local, archive, head, evidence, scratch, checkpoint);
    if (auto *error = pending_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &pending = *pending_result.value_if();

    return submit_archive(client, path, head, pending, scratch, checkpoint);
}

Result<std::string> publish_archive(std::string_view depot_path, const artifacts::ZipExport &archive,
                                    const artifacts::ArchiveVersion &version, const fs::path &scratch,
                                    const std::function<Result<void>()> &checkpoint)
{
    auto grant_result = validate_archive_publication_grant(depot_path, scratch);
    if (auto *error = grant_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto client_result = connect(depot_path);
    if (auto *error = client_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return publish_bound_archive(*client_result.value_if(), std::string(depot_path), archive.path,
                                 {version, archive.archive}, scratch, checkpoint);
}
} // namespace dh::source_control
