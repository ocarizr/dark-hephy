#include "manifest_encoding.hpp"
#include "zip_io.hpp"
#include "zip_records.hpp"
#include <artifacts/verified_archive.hpp>
#include <platform_contracts/paths.hpp>
#include <platform_contracts/windows_files.hpp>

namespace fs = std::filesystem;

namespace dh::artifacts
{
using namespace platform::windows_files;
using platform::generic_path_to_utf8;
using platform::inspect_path;
using platform::PathKind;

class ZipExportAccess
{
  public:
    static ZipExport verified(fs::path path, FileEvidence archive, ContentIdentity content,
                              std::optional<ContentQualification> policy,
                              std::array<std::uint32_t, 3> identity)
    {
        return {std::move(path), std::move(archive), std::move(content), std::move(policy), identity};
    }
};

namespace
{
Result<void> check_zip_name_lengths(const FileInventory &inventory)
{
    for (const auto &[name, evidence] : inventory)
    {
        if (name.size() > zip16_limit)
        {
            return Result<void>::failure(
                {ErrorCode::InvalidInput, "Artifact path exceeds the ZIP filename limit: " + name});
        }
    }

    return Result<void>::success();
}

Result<void> check_zip_stage(const fs::path &root, const FileInventory &inventory, DirectoryPins *pins,
                             const std::function<Result<void>()> &checkpoint)
{
    size_t observed = 0;
    std::error_code status;
    const fs::recursive_directory_iterator end;
    for (fs::recursive_directory_iterator entry(root, status); entry != end && !status;
         entry.increment(status))
    {
        if (checkpoint)
        {
            auto ready = checkpoint();
            if (!ready)
            {
                return ready;
            }
        }

        auto kind = inspect_path(entry->path());
        if (auto *error = kind.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*kind.value_if() == PathKind::Directory)
        {
            if (pins)
            {
                auto pinned = pins->pin(entry->path());
                if (!pinned)
                {
                    return pinned;
                }
            }

            continue;
        }

        auto name = generic_path_to_utf8(entry->path().lexically_relative(root));
        if (auto *error = name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (!inventory.contains(*name.value_if()))
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure, "Unexpected staged artifact file: " + *name.value_if()});
        }

        ++observed;
    }

    if (status)
    {
        return Result<void>::failure(path_error(ErrorCode::IoFailure, status.message(), root));
    }

    if (observed != inventory.size())
    {
        return Result<void>::failure({ErrorCode::NotFound, "Missing staged artifact files"});
    }

    return Result<void>::success();
}

Result<fs::path> zip_temporary_path(const fs::path &directory)
{
    std::array<unsigned char, 16> token{};
    if (BCryptGenRandom(nullptr, token.data(), static_cast<ULONG>(token.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
    {
        return Result<fs::path>::failure(
            {ErrorCode::DependencyFailure, "Cannot reserve a private ZIP filename"});
    }

    std::wstring name = L".archive-";
    for (const auto byte : token)
    {
        name += lower_hex[byte >> 4];
        name += lower_hex[byte & 15];
    }

    return Result<fs::path>::success(directory / (name + L".tmp"));
}

class PrivateZip
{
  public:
    PrivateZip(const File &file, const fs::path &path) : file(file), path(path)
    {
    }

    ~PrivateZip()
    {
        if (!committed)
        {
            discard_open_file(file);
        }
    }

    Result<void> commit(const fs::path &destination)
    {
        auto renamed = rename_open_file_exclusive(file, destination);
        if (renamed)
        {
            committed = true;
        }

        return renamed;
    }

    const File &file;
    const fs::path &path;

  private:
    bool committed = false;
};

Result<void> check_zip_filename(const fs::path &path)
{
    auto name = generic_path_to_utf8(path.filename());
    if (auto *error = name.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return validate_path_component(*name.value_if());
}

} // namespace

Result<void> verify_archive_stage(const VerifiedProduct &product,
                                  const std::function<Result<void>()> &checkpoint)
{
    auto stage = platform::absolute_publication_path(product.stage());
    if (auto *error = stage.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    return verify_artifact_tree(*stage.value_if(), {}, product.manifest().files, checkpoint);
}

Result<FileEvidence> verify_zip(const fs::path &path, const FileInventory &inventory,
                                const std::function<Result<void>()> &checkpoint)
{
    auto valid = validate_inventory(inventory);
    if (auto *error = valid.error_if())
    {
        return Result<FileEvidence>::failure(std::move(*error));
    }

    auto lengths = check_zip_name_lengths(inventory);
    if (auto *error = lengths.error_if())
    {
        return Result<FileEvidence>::failure(std::move(*error));
    }

    auto absolute = platform::absolute_publication_path(path);
    if (auto *error = absolute.error_if())
    {
        return Result<FileEvidence>::failure(std::move(*error));
    }

    auto filename = check_zip_filename(*absolute.value_if());
    if (auto *error = filename.error_if())
    {
        return Result<FileEvidence>::failure(std::move(*error));
    }

    auto pins = DirectoryPins::open(absolute.value_if()->parent_path(), validate_path_component, false);
    if (auto *error = pins.error_if())
    {
        return Result<FileEvidence>::failure(std::move(*error));
    }

    auto file = File::open(*absolute.value_if(), GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    if (auto *error = file.error_if())
    {
        return Result<FileEvidence>::failure(std::move(*error));
    }

    return read_zip(*file.value_if(), *absolute.value_if(), inventory, checkpoint);
}

Result<ZipExport> verify_zip_export(const fs::path &path, const Manifest &manifest,
                                    const FileEvidence &expected,
                                    const std::function<Result<void>()> &checkpoint)
{
    if (!std::holds_alternative<EditorBundle>(manifest.product) &&
        !std::holds_alternative<ToolBundle>(manifest.product))
    {
        return Result<ZipExport>::failure(
            {ErrorCode::InvalidInput, "UGS ZIP resume requires an Editor or tool bundle"});
    }

    auto identity = content_identity(manifest);
    if (auto *error = identity.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    auto lengths = check_zip_name_lengths(manifest.files);
    if (auto *error = lengths.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    auto absolute = platform::absolute_publication_path(path);
    if (auto *error = absolute.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    auto filename = check_zip_filename(*absolute.value_if());
    if (auto *error = filename.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    auto pins = DirectoryPins::open(absolute.value_if()->parent_path(), validate_path_component, false);
    if (auto *error = pins.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    auto file = File::open(*absolute.value_if(), GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    if (auto *error = file.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    auto retained = read_zip(*file.value_if(), *absolute.value_if(), manifest.files, checkpoint);
    if (auto *error = retained.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    if (*retained.value_if() != expected)
    {
        return Result<ZipExport>::failure(
            {ErrorCode::DependencyFailure, "Retained ZIP differs from the pinned producer receipt"});
    }

    auto file_id = file_identity(*file.value_if(), *absolute.value_if());
    if (auto *error = file_id.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    return Result<ZipExport>::success(ZipExportAccess::verified(std::move(*absolute.value_if()), expected,
                                                                std::move(*identity.value_if()), std::nullopt,
                                                                *file_id.value_if()));
}

namespace
{
struct PinnedZipPaths
{
    fs::path stage;
    fs::path output;
    fs::path output_path;
    DirectoryPins source;
};

Result<std::string> export_filename(const VerifiedProduct &product,
                                    const std::function<Result<void>()> &checkpoint)
{
    const auto &manifest = product.manifest();
    auto valid = validate_manifest(manifest);
    if (auto *error = valid.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto report = product.verify_content_report(checkpoint);
    if (auto *error = report.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    const auto &inventory = manifest.files;
    auto lengths = check_zip_name_lengths(inventory);
    if (auto *error = lengths.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    auto stem = manifest.logical_name ? Result<std::string>::success(*manifest.logical_name)
                                      : default_logical_name(manifest.product, manifest.origin);
    if (auto *error = stem.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return zip_filename(*stem.value_if());
}

Result<PinnedZipPaths> pin_export_source(const fs::path &source, const fs::path &directory)
{
    auto stage_absolute = platform::absolute_publication_path(source);
    if (auto *error = stage_absolute.error_if())
    {
        return Result<PinnedZipPaths>::failure(std::move(*error));
    }

    auto output_absolute = platform::absolute_publication_path(directory);
    if (auto *error = output_absolute.error_if())
    {
        return Result<PinnedZipPaths>::failure(std::move(*error));
    }

    const auto &stage_path = *stage_absolute.value_if();
    const auto &output_path = *output_absolute.value_if();
    auto stage_checked = check_artifact_directories(stage_path, true);
    if (auto *error = stage_checked.error_if())
    {
        return Result<PinnedZipPaths>::failure(std::move(*error));
    }

    auto output_checked = check_artifact_directories(output_path, false);
    if (auto *error = output_checked.error_if())
    {
        return Result<PinnedZipPaths>::failure(std::move(*error));
    }

    auto source_pins = DirectoryPins::open(stage_path, validate_path_component, false);
    if (auto *error = source_pins.error_if())
    {
        return Result<PinnedZipPaths>::failure(std::move(*error));
    }

    std::error_code status;
    const auto stage = fs::canonical(stage_path, status);
    if (status)
    {
        return Result<PinnedZipPaths>::failure(
            path_error(ErrorCode::IoFailure, status.message(), stage_path));
    }

    const auto output = fs::weakly_canonical(output_path, status);
    if (status)
    {
        return Result<PinnedZipPaths>::failure(
            path_error(ErrorCode::IoFailure, status.message(), output_path));
    }

    if (contains_path(stage, output) || contains_path(output, stage))
    {
        return Result<PinnedZipPaths>::failure(
            {ErrorCode::InvalidInput, "ZIP export directory overlaps the verified artifact stage"});
    }

    return Result<PinnedZipPaths>::success(
        PinnedZipPaths{stage, output, output_path, std::move(*source_pins.value_if())});
}

Result<fs::path> pin_export_destination(PinnedZipPaths &paths, DirectoryPins &destination_pins,
                                        const FileInventory &inventory, std::string_view filename,
                                        const std::function<Result<void>()> &checkpoint)
{
    const auto &stage = paths.stage;
    const auto &output = paths.output;
    auto verified = check_zip_stage(stage, inventory, &paths.source, checkpoint);
    if (auto *error = verified.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    auto output_pins = DirectoryPins::open(paths.output_path, validate_path_component);
    if (auto *error = output_pins.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    std::error_code status;
    const auto pinned_output = fs::canonical(paths.output_path, status);
    if (status)
    {
        return Result<fs::path>::failure(
            path_error(ErrorCode::IoFailure, status.message(), paths.output_path));
    }

    if (pinned_output != output)
    {
        return Result<fs::path>::failure(
            {ErrorCode::InvalidInput, "ZIP export directory changed during preparation"});
    }

    auto decoded = platform::path_from_utf8(filename);
    if (auto *error = decoded.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    const auto destination = output / *decoded.value_if();
    auto kind = inspect_path(destination);
    if (auto *error = kind.error_if())
    {
        return Result<fs::path>::failure(std::move(*error));
    }

    if (*kind.value_if() != PathKind::Missing)
    {
        return Result<fs::path>::failure(
            path_error(ErrorCode::IoFailure, "ZIP export already exists", destination));
    }

    destination_pins = std::move(*output_pins.value_if());
    return Result<fs::path>::success(destination);
}

Result<ZipExport> commit_zip(const Manifest &manifest, const fs::path &stage, const fs::path &destination,
                             const std::function<Result<void>()> &checkpoint)
{
    const auto &inventory = manifest.files;
    auto content = identify_content(manifest);
    if (auto *error = content.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    // Keep the incomplete file beside the export directory, on the same pinned volume.
    auto temporary = zip_temporary_path(destination.parent_path().parent_path());
    if (auto *error = temporary.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    auto opened = File::open(*temporary.value_if(), GENERIC_WRITE | DELETE, FILE_SHARE_READ, CREATE_NEW);
    if (auto *error = opened.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    PrivateZip archive(*opened.value_if(), *temporary.value_if());
    auto evidence = write_zip(archive.file, archive.path, stage, inventory, checkpoint);
    if (auto *error = evidence.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    auto unchanged = check_zip_stage(stage, inventory, nullptr, checkpoint);
    if (auto *error = unchanged.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    if (checkpoint)
    {
        auto ready = checkpoint();
        if (auto *error = ready.error_if())
        {
            return Result<ZipExport>::failure(std::move(*error));
        }
    }

    auto file_id = file_identity(archive.file, archive.path);
    if (auto *error = file_id.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    auto result = Result<ZipExport>::success(ZipExportAccess::verified(
        destination, std::move(*evidence.value_if()), std::move(*content.value_if()),
        manifest.strict_game ? manifest.strict_game->content_policy : std::nullopt, *file_id.value_if()));
    auto committed = archive.commit(destination);
    if (auto *error = committed.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    return result;
}
} // namespace

Result<ZipExport> export_zip(const VerifiedProduct &product, const fs::path &directory,
                             const std::function<Result<void>()> &checkpoint)
{
    auto filename = export_filename(product, checkpoint);
    if (auto *error = filename.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    auto source = pin_export_source(product.stage(), directory);
    if (auto *error = source.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    DirectoryPins output_pins;
    auto destination = pin_export_destination(*source.value_if(), output_pins, product.manifest().files,
                                              *filename.value_if(), checkpoint);
    if (auto *error = destination.error_if())
    {
        return Result<ZipExport>::failure(std::move(*error));
    }

    return commit_zip(product.manifest(), source.value_if()->stage, *destination.value_if(), checkpoint);
}
} // namespace dh::artifacts
