#include "distribution_detail.hpp"
#include <algorithm>
#include <artifacts/publication_compatibility.hpp>

namespace dh::ugs
{
using namespace detail;

namespace
{
std::string application_version(std::string branch, std::int64_t change)
{
    std::ranges::replace(branch, '/', '+');
    return branch + "-CL-" + std::to_string(change);
}

struct RetainedApplication
{
    source_control::UgsApplicationSource source;
    std::string_view existing;
    std::string version;
};

Result<std::string> ugs_channel_hash(const source_control::UgsApplicationSource &source,
                                     std::string_view name)
{
    return artifacts::sha256(source.channel_sha256 + std::string(name));
}

Result<bool> is_live_application(std::string_view archive_channel,
                                 const source_control::UgsApplicationSource &source)
{
    constexpr auto conflict = "Retained UGS application receipt conflicts with its verified source";
    const auto live = artifacts::ugs_zip_name(artifacts::UgsChannel::Live);
    const auto preview = artifacts::ugs_zip_name(artifacts::UgsChannel::Preview);
    auto live_hash = ugs_channel_hash(source, live);
    if (auto *error = live_hash.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    const bool retained_live = archive_channel == *live_hash.value_if();
    if (!retained_live)
    {
        auto preview_hash = ugs_channel_hash(source, preview);
        if (auto *error = preview_hash.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        if (archive_channel != *preview_hash.value_if())
        {
            return Result<bool>::failure({ErrorCode::InvalidInput, conflict});
        }
    }

    return Result<bool>::success(retained_live);
}

Result<RetainedApplication> retained_application(const json::Fields &fields,
                                                 const source_control::UgsApplicationSource &source)
{
    auto retained_cl = receipt_number(fields, "ugs_source_changelist");
    if (auto *error = retained_cl.error_if())
    {
        return Result<RetainedApplication>::failure(std::move(*error));
    }

    auto archive_channel = required_string(fields, "channel_sha256");
    if (auto *error = archive_channel.error_if())
    {
        return Result<RetainedApplication>::failure(std::move(*error));
    }

    const auto live = artifacts::ugs_zip_name(artifacts::UgsChannel::Live);
    const auto preview = artifacts::ugs_zip_name(artifacts::UgsChannel::Preview);
    auto schema = receipt_number(fields, "schema");
    if (auto *error = schema.error_if())
    {
        return Result<RetainedApplication>::failure(std::move(*error));
    }

    constexpr auto conflict = "Retained UGS application receipt conflicts with its verified source";
    if (*schema.value_if() != 1 || *retained_cl.value_if() == 0 || source.change <= 0 ||
        *retained_cl.value_if() > static_cast<std::uint64_t>(source.change))
    {
        return Result<RetainedApplication>::failure({ErrorCode::InvalidInput, conflict});
    }

    auto inputs = required_string(fields, "inputs_sha256");
    if (auto *error = inputs.error_if())
    {
        return Result<RetainedApplication>::failure(std::move(*error));
    }

    if (*inputs.value_if() != source.inputs_sha256)
    {
        return Result<RetainedApplication>::failure({ErrorCode::InvalidInput, conflict});
    }

    auto retained_live = is_live_application(*archive_channel.value_if(), source);
    if (auto *error = retained_live.error_if())
    {
        return Result<RetainedApplication>::failure(std::move(*error));
    }

    auto retained_source = source;
    retained_source.change = static_cast<std::int64_t>(*retained_cl.value_if());
    const auto version = application_version(source.branch, retained_source.change);
    auto recorded_version = required_string(fields, "version");
    if (auto *error = recorded_version.error_if())
    {
        return Result<RetainedApplication>::failure(std::move(*error));
    }

    if (*recorded_version.value_if() != version)
    {
        return Result<RetainedApplication>::failure(
            {ErrorCode::InvalidInput, "Retained UGS application version differs from its receipt"});
    }

    const auto existing = *retained_live.value_if() ? live : preview;
    return Result<RetainedApplication>::success(
        RetainedApplication{std::move(retained_source), existing, version});
}

Result<Archive> reuse_application(const source_control::UgsApplicationSource &source,
                                  const RetainedApplication &retained, const json::Fields &fields,
                                  std::string_view text, const fs::path &root, const fs::path &output,
                                  const fs::path &receipt, artifacts::UgsChannel channel,
                                  const Checkpoint &checkpoint, const ApplicationPorts &ports)
{
    const auto existing = retained.existing;
    const auto requested = artifacts::ugs_zip_name(channel);
    const auto payload = receipt.parent_path() / "payload";
    auto name = artifacts::project_stem(requested);
    if (auto *error = name.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    auto manifest = application_manifest(payload, {}, std::move(*name.value_if()), retained.source,
                                         retained.version, checkpoint);
    if (auto *error = manifest.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    auto bytes = receipt_number(fields, "archive_bytes");
    if (auto *error = bytes.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    auto digest = required_string(fields, "archive_sha256");
    if (auto *error = digest.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    auto verified = artifacts::verify_zip_export(
        receipt.parent_path() / artifacts::zip_export_directory / fs::path(existing), *manifest.value_if(),
        {*bytes.value_if(), std::string(*digest.value_if())}, checkpoint);
    if (auto *error = verified.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    auto current = ports.materialize({root, ports.revision, {}, checkpoint});
    if (auto *error = current.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    std::error_code status;
    if (*current.value_if() != source || !fs::create_directory(output, status))
    {
        return Result<Archive>::failure(
            {ErrorCode::IoFailure, "UGS application source changed or resume output is already in use"});
    }

    auto archive = requested == existing
                       ? std::move(verified)
                       : artifacts::export_tool_zip(std::move(*manifest.value_if()), payload,
                                                    output / artifacts::zip_export_directory, checkpoint);
    if (auto *error = archive.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    auto recorded = write_text(output / "retained-ugs-update.json", text);
    if (auto *error = recorded.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    auto channel_id = ugs_channel_hash(source, requested);
    if (auto *error = channel_id.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    return Result<Archive>::success(
        Archive{std::move(*archive.value_if()),
                {retained.source.change, {}, std::move(*channel_id.value_if()), source.inputs_sha256}});
}
} // namespace

Result<Archive> resume_application(const fs::path &root, artifacts::UgsChannel channel,
                                   const fs::path &output, const fs::path &receipt,
                                   std::string_view receipt_pin, const Checkpoint &checkpoint,
                                   const ApplicationPorts &ports)
{
    if (!ports.materialize)
    {
        return Result<Archive>::failure({ErrorCode::Unavailable, "UGS application source is unavailable"});
    }

    std::error_code status;
    const auto canonical = fs::canonical(root, status);
    if (status)
    {
        return Result<Archive>::failure(
            {ErrorCode::IoFailure, "Cannot resolve UGS source: " + status.message()});
    }

    auto text = pinned_receipt(canonical, output, receipt, receipt_pin);
    if (auto *error = text.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    auto parsed = json::json_fields(*text.value_if());
    if (auto *error = parsed.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    const auto &fields = *parsed.value_if();
    auto inspected = ports.materialize({root, ports.revision, {}, checkpoint});
    if (auto *error = inspected.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    const auto &source = *inspected.value_if();
    auto evidence = retained_application(fields, source);
    if (auto *error = evidence.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    return reuse_application(source, *evidence.value_if(), fields, *text.value_if(), root, output, receipt,
                             channel, checkpoint, ports);
}

Result<Archive> build_application(const fs::path &root, artifacts::UgsChannel channel, const fs::path &output,
                                  const Checkpoint &checkpoint, const ApplicationPorts &ports)
{
    if (!ports.materialize || !ports.build)
    {
        return Result<Archive>::failure({ErrorCode::Unavailable, "UGS application build is unavailable"});
    }

    const auto work = output / "w";
    std::error_code status;
    fs::create_directory(output, status);
    if (status)
    {
        return Result<Archive>::failure(
            {ErrorCode::IoFailure, "Cannot create UGS build output: " + status.message()});
    }

    auto inspected = ports.materialize({root, ports.revision, work, checkpoint});
    if (auto *error = inspected.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    const auto &source = *inspected.value_if();
    const auto published = output / "published";
    const auto stage = output / "payload";
    const auto version = application_version(source.branch, source.change);
    auto built = ports.build(root, work, output, version);
    if (auto *error = built.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    const auto filename = artifacts::ugs_zip_name(channel);
    auto name = artifacts::project_stem(filename);
    if (auto *error = name.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    auto manifest =
        application_manifest(published, stage, std::move(*name.value_if()), source, version, checkpoint);
    if (auto *error = manifest.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    auto exported = artifacts::export_tool_zip(std::move(*manifest.value_if()), stage,
                                               output / artifacts::zip_export_directory, checkpoint);
    if (auto *error = exported.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    auto channel_id = artifacts::sha256(source.channel_sha256 + std::string(filename));
    if (auto *error = channel_id.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    artifacts::ArchiveVersion provenance{
        source.change, {}, std::move(*channel_id.value_if()), source.inputs_sha256};
    const auto &archive = *exported.value_if();
    const auto receipt = "{\"schema\":1,\"ugs_source_changelist\":" + std::to_string(source.change) +
                         ",\"version\":" + artifacts::json_string(version) +
                         ",\"channel_sha256\":" + artifacts::json_string(provenance.channel_sha256) +
                         ",\"inputs_sha256\":" + artifacts::json_string(provenance.inputs_sha256) +
                         ",\"archive_sha256\":" + artifacts::json_string(archive.archive.sha256) +
                         ",\"archive_bytes\":" + std::to_string(archive.archive.bytes) + "}\n";
    auto recorded = write_text(output / "ugs-update.json", receipt);
    if (auto *error = recorded.error_if())
    {
        return Result<Archive>::failure(std::move(*error));
    }

    return Result<Archive>::success(Archive{std::move(*exported.value_if()), std::move(provenance)});
}
} // namespace dh::ugs
