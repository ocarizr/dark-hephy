#include "distribution_detail.hpp"
#include <algorithm>
#include <array>
#include <artifacts/publication_compatibility.hpp>
#include <fstream>
#include <models/path_text.hpp>
#include <platform_contracts/legacy/paths.hpp>
#include <result/throwing_boundary.hpp>

namespace dh::ugs
{
using namespace detail;

namespace
{
std::string lower(std::string value)
{
    for (auto &letter : value)
    {
        if (letter >= 'A' && letter <= 'Z')
        {
            letter += 'a' - 'A';
        }
    }

    return value;
}

void check_path(const fs::path &root, const fs::path &path)
{
    if (fs::canonical(path) != path || !artifacts::contains_path(root, path))
    {
        throw std::runtime_error("UGS input escapes its root or crosses a linked directory");
    }

    for (const auto &component : path.lexically_relative(root))
    {
        artifacts::validate_path_component(path_utf8(component));
    }
}

} // namespace

namespace
{
bool runtime_path(const fs::path &path)
{
    const auto file = lower(generic_path_utf8(path.filename()));
    const auto ext = lower(generic_path_utf8(path.extension()));
    constexpr std::array forbidden{"cache", "caches", "obj", "source", ".git", ".vs", "secrets"};
    for (const auto &part : path)
    {
        const auto key = lower(generic_path_utf8(part));
        if (std::ranges::find(forbidden, key) != forbidden.end())
        {
            return false;
        }
    }

    if (file == "toolbox.json")
    {
        return true;
    }

    return ext == ".exe" || ext == ".dll" || file.ends_with(".deps.json") ||
           file.ends_with(".runtimeconfig.json");
}

void require_x64_application(const fs::path &path)
{
    std::ifstream file(path, std::ios::binary);
    std::array<unsigned char, 64> dos{};
    file.read(reinterpret_cast<char *>(dos.data()), dos.size());
    const auto offset = static_cast<unsigned>(dos[60]) | (static_cast<unsigned>(dos[61]) << 8) |
                        (static_cast<unsigned>(dos[62]) << 16) | (static_cast<unsigned>(dos[63]) << 24);
    if (!file || dos[0] != 'M' || dos[1] != 'Z' || offset < dos.size())
    {
        throw std::runtime_error("UGS application has an invalid Windows executable header");
    }

    std::array<unsigned char, 6> pe{};
    file.seekg(offset);
    file.read(reinterpret_cast<char *>(pe.data()), pe.size());
    if (!file || pe != std::array<unsigned char, 6>{'P', 'E', 0, 0, 0x64, 0x86})
    {
        throw std::runtime_error("UGS application requires a Win64 executable");
    }
}

void require_informational_version(const fs::path &path, const std::string &version)
{
    std::ifstream input(path, std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(input), {}};
    // The UTF-8 assembly attribute is emitted even when the Windows resource is localized.
    if (bytes.find(version) == bytes.npos)
    {
        throw std::runtime_error("UGS assembly does not contain the expected informational version");
    }
}

artifacts::Manifest application_manifest(const fs::path &published, const fs::path &destination,
                                         std::string name, const source_control::UgsApplicationSource &source,
                                         const std::string &version, const Checkpoint &checkpoint)
{
    constexpr std::array required{"UnrealGameSync.exe",
                                  "UnrealGameSync.dll",
                                  "UnrealGameSync.deps.json",
                                  "UnrealGameSync.runtimeconfig.json",
                                  "ugs.exe",
                                  "ugs.dll",
                                  "ugs.deps.json",
                                  "ugs.runtimeconfig.json",
                                  "UnrealGameSyncShared.dll",
                                  "EpicGames.Perforce.dll",
                                  "System.Windows.Forms.dll",
                                  "coreclr.dll",
                                  "hostfxr.dll",
                                  "hostpolicy.dll",
                                  "Toolbox.json"};
    for (const auto *name_required : required)
    {
        if (!fs::is_regular_file(published / name_required) || fs::file_size(published / name_required) == 0)
        {
            throw std::runtime_error("UGS publish is missing required runtime file " +
                                     std::string(name_required));
        }
    }

    for (const auto *file : {"UnrealGameSync.exe", "ugs.exe"})
    {
        require_x64_application(published / file);
    }

    for (const auto *file : {"UnrealGameSync.dll", "ugs.dll"})
    {
        require_informational_version(published / file, version);
    }

    artifacts::FileInventory files;
    for (const auto &entry : fs::recursive_directory_iterator(published))
    {
        check_path(published, entry.path());
        const auto relative = entry.path().lexically_relative(published);
        if (entry.is_directory())
        {
            continue;
        }

        if (!entry.is_regular_file())
        {
            throw std::runtime_error("UGS publish contains an unsupported filesystem entry");
        }

        if (runtime_path(relative))
        {
            if (destination.empty())
            {
                files.emplace(generic_path_utf8(relative), artifacts::measure(entry.path(), checkpoint));
            }
            else
            {
                const auto target = destination / relative;
                fs::create_directories(target.parent_path());
                files.emplace(generic_path_utf8(relative),
                              artifacts::copy_verified_file(entry.path(), target, checkpoint));
            }
        }
        else if (destination.empty())
        {
            throw std::runtime_error("Retained UGS payload contains a non-runtime file");
        }
    }

    artifacts::Origin origin;
    origin.source_provider = artifacts::SourceProvider::Perforce;
    origin.source_revision = std::to_string(source.change);
    origin.source_changelist = source.change;
    origin.source_code_changelist = source.change;
    artifacts::Manifest manifest{
        artifacts::ToolBundle{}, std::move(origin), std::move(files), {}, std::move(name)};
    artifacts::validate_manifest(manifest);
    return manifest;
}
} // namespace

Archive resume_application(const fs::path &root, artifacts::UgsChannel channel, const fs::path &output,
                           const fs::path &receipt, std::string_view receipt_pin,
                           const std::function<void()> &checkpoint, const ApplicationPorts &ports)
{
    const auto text = pinned_receipt(fs::canonical(root), output, receipt, receipt_pin);
    const auto fields = dh::legacy::metadata_or_throw(json::json_fields(text));
    const auto source = ports.materialize({root, ports.revision, {}, checkpoint});
    const auto retained_cl = receipt_number(fields, "ugs_source_changelist");
    const auto archive_channel = required_string(fields, "channel_sha256");
    const auto live = artifacts::ugs_zip_name(artifacts::UgsChannel::Live);
    const auto preview = artifacts::ugs_zip_name(artifacts::UgsChannel::Preview);
    const auto channel_hash = [&](std::string_view name) {
        return artifacts::sha256(source.channel_sha256 + std::string(name));
    };
    if (receipt_number(fields, "schema") != 1 || retained_cl == 0 ||
        retained_cl > static_cast<std::uint64_t>(source.change) ||
        required_string(fields, "inputs_sha256") != source.inputs_sha256 ||
        (archive_channel != channel_hash(live) && archive_channel != channel_hash(preview)))
    {
        throw std::invalid_argument("Retained UGS application receipt conflicts with its verified source");
    }

    auto retained_source = source;
    retained_source.change = static_cast<std::int64_t>(retained_cl);
    auto branch = source.branch;
    std::ranges::replace(branch, '/', '+');
    const auto version = branch + "-CL-" + std::to_string(retained_cl);
    if (required_string(fields, "version") != version)
    {
        throw std::invalid_argument("Retained UGS application version differs from its receipt");
    }

    const auto existing = archive_channel == channel_hash(live) ? live : preview;
    const auto requested = artifacts::ugs_zip_name(channel);
    const auto payload = receipt.parent_path() / "payload";
    auto manifest = application_manifest(payload, {}, path_utf8(from_utf8(requested).stem()), retained_source,
                                         version, checkpoint);
    const auto verified = artifacts::verify_zip_export(
        receipt.parent_path() / artifacts::zip_export_directory / from_utf8(existing), manifest,
        {receipt_number(fields, "archive_bytes"), std::string(required_string(fields, "archive_sha256"))},
        checkpoint);
    if (ports.materialize({root, ports.revision, {}, checkpoint}) != source || !fs::create_directory(output))
    {
        throw std::runtime_error("UGS application source changed or resume output is already in use");
    }

    const auto archive =
        requested == existing
            ? verified
            : artifacts::export_tool_zip(std::move(manifest), payload,
                                         output / artifacts::zip_export_directory, checkpoint);
    write_text(output / "retained-ugs-update.json", text);
    return {archive, {retained_source.change, {}, channel_hash(requested), source.inputs_sha256}};
}

Archive build_application(const fs::path &root, artifacts::UgsChannel channel, const fs::path &output,
                          const std::function<void()> &checkpoint, const ApplicationPorts &ports)
{
    const auto work = output / "w";
    fs::create_directory(output);
    auto source = ports.materialize({root, ports.revision, work, checkpoint});

    const auto published = output / "published";
    const auto stage = output / "payload";
    std::ranges::replace(source.branch, '/', '+');
    const auto version = source.branch + "-CL-" + std::to_string(source.change);
    ports.build(root, work, output, version);

    const auto filename = fs::path(artifacts::ugs_zip_name(channel));
    auto manifest =
        application_manifest(published, stage, path_utf8(filename.stem()), source, version, checkpoint);
    const auto archive = artifacts::export_tool_zip(std::move(manifest), stage,
                                                    output / artifacts::zip_export_directory, checkpoint);
    const artifacts::ArchiveVersion provenance{
        source.change,
        {},
        artifacts::sha256(source.channel_sha256 + generic_path_utf8(filename)),
        source.inputs_sha256};
    std::ofstream receipt(output / "ugs-update.json", std::ios::binary);
    receipt.exceptions(std::ios::badbit | std::ios::failbit);
    receipt << "{\"schema\":1,\"ugs_source_changelist\":" << source.change
            << ",\"version\":" << artifacts::json_string(version)
            << ",\"channel_sha256\":" << artifacts::json_string(provenance.channel_sha256)
            << ",\"inputs_sha256\":" << artifacts::json_string(provenance.inputs_sha256)
            << ",\"archive_sha256\":" << artifacts::json_string(archive.archive.sha256)
            << ",\"archive_bytes\":" << archive.archive.bytes << "}\n";
    receipt.close();
    return {archive, provenance};
}
} // namespace dh::ugs
