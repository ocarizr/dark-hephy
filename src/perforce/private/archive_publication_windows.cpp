#include "provider_detail.hpp"

namespace dh::source_control
{
namespace fs = std::filesystem;

using namespace detail;

namespace
{
void require_command(Result<void> result)
{
    if (auto *error = result.error_if())
    {
        throw EvidenceError(std::move(error->message));
    }
}

constexpr unsigned archive_timeout_ms = 4 * 60 * 60 * 1000u;
constexpr std::string_view marker = "darkhephy-archive-v1";

struct Head
{
    std::int64_t revision;
    std::int64_t change;
    bool operator==(const Head &) const = default;
};

std::optional<Head> archive_head(const Client &client, const std::string &path)
{
    const auto rows = client.read({"fstat", "-T", "depotFile,headRev,headChange,headAction", path},
                                  {"depotFile", "headRev", "headChange", "headAction"}, true);
    if (rows.empty())
    {
        return {};
    }

    const auto &row = rows.front();
    if (rows.size() == 1 && field(row, "depotFile") == path && !row.contains("headRev") &&
        !row.contains("headChange") && !row.contains("headAction"))
    {
        // fstat also reports a mapped file opened for its first add.
        return {};
    }

    const auto action = field(row, "headAction");
    if (rows.size() != 1 || field(row, "depotFile") != path || action == "delete" ||
        action == "move/delete" || action == "purge")
    {
        fail("Perforce ZIP HEAD is ambiguous, deleted or purged");
    }

    return Head{number(field(row, "headRev")), number(field(row, "headChange"))};
}

struct ArchiveEvidence
{
    artifacts::ArchiveVersion version;
    artifacts::FileEvidence file;
    bool operator==(const ArchiveEvidence &) const = default;
};

std::string description(const ArchiveEvidence &evidence)
{
    const auto &v = evidence.version;
    const auto &file = evidence.file;
    return "[CL " + std::to_string(v.code_change) + "] " + std::string(marker) + " " +
           std::to_string(v.project_change.value_or(0)) + " " + v.channel_sha256 + " " + v.inputs_sha256 +
           " " + file.sha256 + " " + std::to_string(file.bytes);
}

std::optional<ArchiveEvidence> parse_archive_description(std::string_view desc)
{
    std::istringstream line{std::string(desc)};
    std::string cl, code, tag, project, channel, inputs, sha, size, extra;
    if (!(line >> cl >> code >> tag >> project >> channel >> inputs >> sha >> size) || line >> extra ||
        cl != "[CL" || !code.ends_with(']') || tag != marker || !digest(channel) || !digest(inputs) ||
        !digest(sha))
    {
        return {};
    }

    code.pop_back();
    return ArchiveEvidence{
        {number(code), project == "0" ? std::nullopt : std::optional(number(project)), channel, inputs},
        {static_cast<std::uint64_t>(number(size)), sha}};
}

std::optional<ArchiveEvidence> committed(const Client &client, const std::string &path, Head head)
{
    const auto row =
        client.one({"describe", "-s", std::to_string(head.change)},
                   {"change", "status", "user", "client", "desc", "depotFile0", "depotFile1", "rev0"});
    if (field(row, "status") != "submitted" || number(field(row, "change")) != head.change ||
        field(row, "user") != client.user || field(row, "client") != client.name ||
        field(row, "depotFile0") != path || row.contains("depotFile1") ||
        number(field(row, "rev0")) != head.revision)
    {
        return {};
    }

    return parse_archive_description(field(row, "desc"));
}

artifacts::FileEvidence read_archive(const Client &client, const std::string &path, Head head,
                                     const fs::path &scratch, const std::function<void()> &checkpoint)
{
    const auto copy = scratch / "readback.zip";
    auto printed = client.write(
        {"print", "-q", "-o", generic(copy), path + "#" + std::to_string(head.revision)}, archive_timeout_ms);
    if (!printed)
    {
        std::error_code cleanup;
        fs::remove(copy, cleanup);
        if (cleanup)
        {
            printed.error_if()->message += "; cannot remove incomplete Perforce readback";
        }

        require_command(std::move(printed));
    }

    const auto file = artifacts::measure(copy, checkpoint);
    fs::remove(copy);
    return file;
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

std::unique_ptr<platform::ExclusiveFileLock> lock_publisher(const fs::path &root)
{
    std::error_code error;
    auto lock = platform::ExclusiveFileLock::try_open(root / ".darkhephy-publisher.lock", error);
    if (!lock)
    {
        fail("Perforce publisher client is already in use");
    }

    return lock;
}

std::string_view description_line(std::string_view text)
{
    while (text.ends_with('\n') || text.ends_with('\r'))
    {
        text.remove_suffix(1);
    }

    return text;
}

std::string find_pending(const Client &client, const std::string &desc)
{
    const auto changes = client.read({"changes", "-s", "pending", "-c", client.name, "-u", client.user, "-l"},
                                     {"change", "desc", "client", "user", "status"}, true);
    std::string result;
    for (const auto &row : changes)
    {
        if (field(row, "client") == client.name && field(row, "user") == client.user &&
            field(row, "status") == "pending" && description_line(field(row, "desc")) == desc)
        {
            if (!result.empty())
            {
                fail("More than one pending Perforce changelist matches this upload");
            }

            result = std::to_string(number(field(row, "change")));
        }
    }

    return result;
}

std::string open_pending(const Client &client, const std::string &desc, const fs::path &scratch)
{
    auto pending = find_pending(client, desc);
    if (!pending.empty())
    {
        return pending;
    }

    const auto input = scratch / "change.form";
    const auto form = "Change: new\nClient: " + client.name + "\nUser: " + client.user +
                      "\nDescription:\n\t" + desc + "\nFiles:\n";
    const auto written = platform::create_exclusive_file(input, form);
    if (written == platform::ExclusiveWrite::CannotCreate)
    {
        fail("Cannot create Perforce publication changelist form");
    }

    if (written == platform::ExclusiveWrite::Incomplete)
    {
        std::error_code cleanup;
        fs::remove(input, cleanup);
        fail(cleanup ? "Cannot write or remove incomplete Perforce changelist form"
                     : "Cannot write Perforce publication changelist form");
    }

    auto created = client.write({"change", "-i"}, small_command_timeout_ms, input);
    std::error_code cleanup;
    fs::remove(input, cleanup);
    if (!created)
    {
        if (cleanup)
        {
            created.error_if()->message += "; cannot remove Perforce changelist form";
        }

        require_command(std::move(created));
    }

    if (cleanup)
    {
        fail("Cannot remove Perforce publication changelist form");
    }

    pending = find_pending(client, desc);
    if (pending.empty())
    {
        fail("Cannot identify the newly created Perforce publication changelist");
    }

    return pending;
}

struct PendingArchive
{
    std::string change;
    ArchiveEvidence evidence;
};

void stage_pending(const Client &client, const std::string &path, const fs::path &local,
                   const artifacts::ZipExport &archive, const std::optional<Head> &head,
                   const ArchiveEvidence &candidate, const fs::path &scratch,
                   const std::function<void()> &checkpoint)
{
    if (fs::exists(local))
    {
        fs::permissions(local, fs::perms::owner_write, fs::perm_options::add);
        fs::remove(local);
    }

    if (artifacts::copy_verified_file(archive.path, local, checkpoint) != archive.archive)
    {
        fail("Archive changed while staging the Perforce upload");
    }

    const auto pending = open_pending(client, description(candidate), scratch);
    if (head)
    {
        require_command(client.write({"sync", "-k", path + "#" + std::to_string(head->revision)}));
        require_command(client.write({"edit", "-c", pending, "-t", "binary+Fl", path}));
    }
    else
    {
        require_command(client.write({"add", "-c", pending, "-t", "binary+Fl", generic(local)}));
    }
}

const Row &verify_pending_file(const Rows &open, const std::string &path, const std::optional<Head> &head)
{
    const auto &file = open.front();
    if (open.size() != 1 || field(file, "depotFile") != path || field(file, "change") == "default" ||
        field(file, "action") != (head ? "edit" : "add") ||
        (head && number(field(file, "rev")) != head->revision))
    {
        fail("Publisher client contains an unrecognized or stale pending file");
    }

    return file;
}

PendingArchive prepare_submit(const Client &client, const std::string &path, const fs::path &local,
                              const artifacts::ZipExport &archive, const std::optional<Head> &head,
                              const ArchiveEvidence &candidate, const fs::path &scratch,
                              const std::function<void()> &checkpoint)
{
    auto open = client.read({"opened"}, {"depotFile", "action", "change", "rev"}, true);
    if (open.empty())
    {
        stage_pending(client, path, local, archive, head, candidate, scratch, checkpoint);
        open = client.read({"opened"}, {"depotFile", "action", "change", "rev"});
        if (open.empty())
        {
            fail("Perforce archive was not opened in the numbered publication change");
        }
    }

    const auto &file = verify_pending_file(open, path, head);
    const std::string pending(field(file, "change"));
    const auto row = client.one({"change", "-o", pending}, {"Status", "Description", "User", "Client"});
    const auto evidence = parse_archive_description(field(row, "Description"));
    if (!evidence || field(row, "Status") != "pending" || field(row, "User") != client.user ||
        field(row, "Client") != client.name ||
        candidate.version.code_change != evidence->version.code_change ||
        artifacts::archive_update(candidate.version, evidence->version) !=
            artifacts::EditorArchiveDecision::Reuse ||
        artifacts::measure(local, checkpoint) != evidence->file ||
        client.read({"opened", "-c", pending}, {"depotFile"}).size() != 1)
    {
        fail("Perforce pending change does not belong to this exact upload");
    }

    return {pending, *evidence};
}

void verify_legacy_migration(const Client &client, Head head, const artifacts::FileEvidence &bytes,
                             const artifacts::ArchiveVersion &version)
{
    const auto prefix = std::to_string(head.revision) + ":" + bytes.sha256 + ":";
    const auto grant = setting("DARKHEPHY_P4_PUBLISH_MIGRATION");
    if (!grant.starts_with(prefix))
    {
        fail("Legacy archive requires an exact revision and digest in the operator migration grant");
    }

    const auto reviewed = grant.substr(prefix.size());
    if (reviewed == "placeholder" && version.project_change)
    {
        const auto row = client.one({"describe", "-s", std::to_string(head.change)}, {"desc"});
        const auto description = field(row, "desc");
        if (description.starts_with("[CL") || description.find(marker) != std::string::npos)
        {
            fail("A versioned Editor head cannot migrate as a placeholder");
        }
    }
    else if (version.code_change <= number(reviewed))
    {
        fail("Legacy archive migration requires a reviewed earlier code CL");
    }
}

std::optional<std::string> verify_prior_archive(const Client &client, const std::string &path, Head head,
                                                const artifacts::ArchiveVersion &version,
                                                const fs::path &scratch,
                                                const std::function<void()> &checkpoint)
{
    const auto prior = committed(client, path, head);
    const auto bytes = read_archive(client, path, head, scratch, checkpoint);
    if (prior)
    {
        if (bytes != prior->file)
        {
            fail("Perforce readback differs from trusted submission evidence");
        }

        if (artifacts::archive_update(version, prior->version) == artifacts::EditorArchiveDecision::Reuse)
        {
            return publication_receipt(path, head, *prior, true);
        }
    }
    else
    {
        verify_legacy_migration(client, head, bytes, version);
    }

    return std::nullopt;
}

} // namespace

std::string publish_archive(std::string_view depot_path, const artifacts::ZipExport &archive,
                            const artifacts::ArchiveVersion &version, const fs::path &scratch,
                            const std::function<void()> &checkpoint)
{
    auto grant = validate_archive_publication_grant(depot_path, scratch);
    if (auto *error = grant.error_if())
    {
        if (error->code == ErrorCode::InvalidInput)
        {
            throw std::invalid_argument(std::move(error->message));
        }

        throw EvidenceError(std::move(error->message));
    }

    const Client client(depot_path);
    const auto lock = lock_publisher(client.root);
    const std::string path(depot_path);
    const auto &local = client.publication_file;
    if (archive.path.filename() != local.filename() ||
        artifacts::measure(archive.path, checkpoint) != archive.archive || !fs::create_directory(scratch))
    {
        fail("Perforce ZIP, mapped file or isolated scratch does not match the grant");
    }

    const auto head = archive_head(client, path);
    if (head)
    {
        if (auto reused = verify_prior_archive(client, path, *head, version, scratch, checkpoint))
        {
            return std::move(*reused);
        }
    }

    fs::create_directories(local.parent_path());
    const ArchiveEvidence evidence{version, archive.archive};
    const auto pending = prepare_submit(client, path, local, archive, head, evidence, scratch, checkpoint);
    if (archive_head(client, path) != head)
    {
        fail("Perforce ZIP HEAD changed while staging the submit");
    }

    // The client response can be lost after the server commits the change.
    const auto submission = client.write({"submit", "-c", pending.change}, archive_timeout_ms);
    const auto submitted = archive_head(client, path);
    if (!submitted || submitted == head)
    {
        if (const auto *error = submission.error_if())
        {
            throw EvidenceError(
                error->message +
                "; Perforce submit did not advance the depot revision. Check the dedicated client "
                "before retrying.");
        }

        fail("Perforce submit did not advance the depot revision. Check the dedicated client before "
             "retrying.");
    }

    if (committed(client, path, *submitted) != pending.evidence)
    {
        fail("Perforce submit advanced the head but its version evidence differs from this upload");
    }

    if (read_archive(client, path, *submitted, scratch, checkpoint) != pending.evidence.file)
    {
        fail("Perforce submitted archive does not match the staged bytes");
    }

    return publication_receipt(path, *submitted, pending.evidence, false);
}
} // namespace dh::source_control
