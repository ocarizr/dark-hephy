#include "publication_detail.hpp"

namespace dh::source_control::detail
{
Result<artifacts::EditorArchiveDecision> archive_decision(const artifacts::ArchiveVersion &candidate,
                                                          const artifacts::ArchiveVersion &previous)
{
    // CPP-11 Artifacts owns validation of the candidate and successor version.
    try
    {
        return Result<artifacts::EditorArchiveDecision>::success(
            artifacts::archive_update(candidate, previous));
    }
    catch (const std::invalid_argument &error)
    {
        return Result<artifacts::EditorArchiveDecision>::failure({ErrorCode::InvalidInput, error.what()});
    }
}

std::string_view description_line(std::string_view text)
{
    while (text.ends_with('\n') || text.ends_with('\r'))
    {
        text.remove_suffix(1);
    }

    return text;
}

Result<std::optional<std::string>> find_pending(const Client &client, const std::string &desc)
{
    auto changes_result =
        client.read({"changes", "-s", "pending", "-c", client.name, "-u", client.user, "-l"},
                    {"change", "desc", "client", "user", "status"}, true);
    if (auto *error = changes_result.error_if())
    {
        return Result<std::optional<std::string>>::failure(std::move(*error));
    }

    const auto &changes = *changes_result.value_if();
    std::optional<std::string> result;
    for (const auto &row : changes)
    {
        if (field(row, "client") == client.name && field(row, "user") == client.user &&
            field(row, "status") == "pending" && description_line(field(row, "desc")) == desc)
        {
            if (result)
            {
                return Result<std::optional<std::string>>::failure(
                    evidence_error("More than one pending Perforce changelist matches this upload"));
            }

            auto change_result = number(field(row, "change"));
            if (auto *error = change_result.error_if())
            {
                return Result<std::optional<std::string>>::failure(std::move(*error));
            }

            const auto &change = *change_result.value_if();

            result = std::to_string(change);
        }
    }

    return Result<std::optional<std::string>>::success(std::move(result));
}

Result<std::string> open_pending(const Client &client, const std::string &desc, const fs::path &scratch)
{
    auto pending_result = find_pending(client, desc);
    if (auto *error = pending_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &pending = *pending_result.value_if();
    if (pending)
    {
        return Result<std::string>::success(*pending);
    }

    const auto input = scratch / "change.form";
    const auto form = "Change: new\nClient: " + client.name + "\nUser: " + client.user +
                      "\nDescription:\n\t" + desc + "\nFiles:\n";
    const auto written = platform::create_exclusive_file(input, form);
    if (written == platform::ExclusiveWrite::CannotCreate)
    {
        return Result<std::string>::failure(
            evidence_error("Cannot create Perforce publication changelist form"));
    }

    if (written == platform::ExclusiveWrite::Incomplete)
    {
        std::error_code cleanup;
        fs::remove(input, cleanup);
        return Result<std::string>::failure(
            evidence_error(cleanup ? "Cannot write or remove incomplete Perforce changelist form"
                                   : "Cannot write Perforce publication changelist form"));
    }

    auto created = client.write({"change", "-i"}, small_command_timeout_ms, input);
    std::error_code cleanup;
    fs::remove(input, cleanup);
    if (auto *error = created.error_if())
    {
        if (cleanup)
        {
            error->message += "; cannot remove Perforce changelist form";
        }

        return Result<std::string>::failure(std::move(*error));
    }

    if (cleanup)
    {
        return Result<std::string>::failure(
            evidence_error("Cannot remove Perforce publication changelist form"));
    }

    auto opened_result = find_pending(client, desc);
    if (auto *error = opened_result.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &opened = *opened_result.value_if();
    if (!opened)
    {
        return Result<std::string>::failure(
            evidence_error("Cannot identify the newly created Perforce publication changelist"));
    }

    return Result<std::string>::success(*opened);
}

Result<void> stage_pending(const Client &client, const std::string &path, const fs::path &local,
                           const artifacts::ZipExport &archive, const std::optional<Head> &head,
                           const ArchiveEvidence &candidate, const fs::path &scratch,
                           const std::function<void()> &checkpoint)
{
    std::error_code status;
    if (fs::exists(local, status))
    {
        fs::permissions(local, fs::perms::owner_write, fs::perm_options::add, status);
        if (!status)
        {
            fs::remove(local, status);
        }
    }

    if (status)
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Cannot stage the mapped Perforce upload"});
    }

    auto file_result =
        inspect_artifact([&] { return artifacts::copy_verified_file(archive.path, local, checkpoint); },
                         "Cannot copy the verified Perforce archive");
    if (auto *error = file_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &file = *file_result.value_if();

    if (file != archive.archive)
    {
        return Result<void>::failure(evidence_error("Archive changed while staging the Perforce upload"));
    }

    auto pending_result = open_pending(client, description(candidate), scratch);
    if (auto *error = pending_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &pending = *pending_result.value_if();

    if (head)
    {
        auto synced_result = client.write({"sync", "-k", path + "#" + std::to_string(head->revision)});
        if (auto *error = synced_result.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return client.write({"edit", "-c", pending, "-t", "binary+Fl", path});
    }

    auto name_result = generic(local);
    if (auto *error = name_result.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    const auto &name = *name_result.value_if();

    return client.write({"add", "-c", pending, "-t", "binary+Fl", name});
}

Result<std::string> verify_pending_file(const Rows &open, const std::string &path,
                                        const std::optional<Head> &head)
{
    constexpr auto stale = "Publisher client contains an unrecognized or stale pending file";
    if (open.size() != 1)
    {
        return Result<std::string>::failure(evidence_error(stale));
    }

    const auto &file = open.front();
    if (field(file, "depotFile") != path || field(file, "change") == "default" ||
        field(file, "action") != (head ? "edit" : "add"))
    {
        return Result<std::string>::failure(evidence_error(stale));
    }

    if (head)
    {
        auto revision_result = number(field(file, "rev"));
        if (auto *error = revision_result.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        const auto &revision = *revision_result.value_if();

        if (revision != head->revision)
        {
            return Result<std::string>::failure(evidence_error(stale));
        }
    }

    return Result<std::string>::success(field(file, "change"));
}

Result<Rows> pending_files(const Client &client, const std::string &path, const fs::path &local,
                           const artifacts::ZipExport &archive, const std::optional<Head> &head,
                           const ArchiveEvidence &candidate, const fs::path &scratch,
                           const std::function<void()> &checkpoint)
{
    auto open = client.read({"opened"}, {"depotFile", "action", "change", "rev"}, true);
    if (!open || !open.value_if()->empty())
    {
        return open;
    }

    auto staged_result = stage_pending(client, path, local, archive, head, candidate, scratch, checkpoint);
    if (auto *error = staged_result.error_if())
    {
        return Result<Rows>::failure(std::move(*error));
    }

    return client.read({"opened"}, {"depotFile", "action", "change", "rev"});
}

static bool matches_pending(const Row &row, const Client &client, const ArchiveEvidence &candidate,
                            const std::optional<ArchiveEvidence> &evidence)
{
    return evidence && field(row, "Status") == "pending" && field(row, "User") == client.user &&
           field(row, "Client") == client.name &&
           candidate.version.code_change == evidence->version.code_change;
}

Result<PendingArchive> prepare_submit(const Client &client, const std::string &path, const fs::path &local,
                                      const artifacts::ZipExport &archive, const std::optional<Head> &head,
                                      const ArchiveEvidence &candidate, const fs::path &scratch,
                                      const std::function<void()> &checkpoint)
{
    auto open_result = pending_files(client, path, local, archive, head, candidate, scratch, checkpoint);
    if (auto *error = open_result.error_if())
    {
        return Result<PendingArchive>::failure(std::move(*error));
    }

    const auto &open = *open_result.value_if();
    auto pending_result = verify_pending_file(open, path, head);
    if (auto *error = pending_result.error_if())
    {
        return Result<PendingArchive>::failure(std::move(*error));
    }

    const auto &pending = *pending_result.value_if();
    auto row_result = client.one({"change", "-o", pending}, {"Status", "Description", "User", "Client"});
    if (auto *error = row_result.error_if())
    {
        return Result<PendingArchive>::failure(std::move(*error));
    }

    const auto &row = *row_result.value_if();
    auto evidence_result = parse_archive_description(field(row, "Description"));
    if (auto *error = evidence_result.error_if())
    {
        return Result<PendingArchive>::failure(std::move(*error));
    }

    const auto &evidence = *evidence_result.value_if();

    constexpr auto mismatch = "Perforce pending change does not belong to this exact upload";
    if (!matches_pending(row, client, candidate, evidence))
    {
        return Result<PendingArchive>::failure(evidence_error(mismatch));
    }

    auto decision_result = archive_decision(candidate.version, evidence->version);
    if (auto *error = decision_result.error_if())
    {
        return Result<PendingArchive>::failure(std::move(*error));
    }

    const auto &decision = *decision_result.value_if();

    if (decision != artifacts::EditorArchiveDecision::Reuse)
    {
        return Result<PendingArchive>::failure(evidence_error(mismatch));
    }

    auto file_result = inspect_artifact([&] { return artifacts::measure(local, checkpoint); }, mismatch);
    if (auto *error = file_result.error_if())
    {
        return Result<PendingArchive>::failure(std::move(*error));
    }

    const auto &file = *file_result.value_if();

    if (file != evidence->file)
    {
        return Result<PendingArchive>::failure(evidence_error(mismatch));
    }

    auto pending_paths_result = client.read({"opened", "-c", pending}, {"depotFile"});
    if (auto *error = pending_paths_result.error_if())
    {
        return Result<PendingArchive>::failure(std::move(*error));
    }

    const auto &pending_paths = *pending_paths_result.value_if();

    if (pending_paths.size() != 1)
    {
        return Result<PendingArchive>::failure(evidence_error(mismatch));
    }

    return Result<PendingArchive>::success(PendingArchive{pending, *evidence});
}

} // namespace dh::source_control::detail
