#include "manifest_encoding.hpp"
#include "publication_stage.hpp"
#include "zip_io.hpp"
#include <algorithm>
#include <array>
#include <artifacts/publication_compatibility.hpp>
#include <chrono>
#include <limits>
#include <optional>
#include <platform_contracts/effects.hpp>
#include <platform_contracts/legacy/paths.hpp>
#include <platform_contracts/windows_files.hpp>
#include <result/throwing_boundary.hpp>
#include <set>
#include <span>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace dh::artifacts
{
using namespace platform::windows_files;
using platform::generic_path_utf8;
using platform::inspect_path;
using platform::PathKind;

namespace
{
void read_exact(const File &file, const fs::path &path, std::span<unsigned char> bytes)
{
    if (dh::legacy::value_or_throw(read_zip_bytes(file, path, bytes)) != bytes.size())
    {
        throw std::runtime_error("Truncated ZIP data or staged input: " + generic_path_utf8(path));
    }
}

void require_eof(const File &file, const fs::path &path)
{
    std::array<unsigned char, 1> extra{};
    if (dh::legacy::value_or_throw(read_zip_bytes(file, path, extra)) != 0)
    {
        throw std::runtime_error("Unexpected trailing ZIP data or staged input: " + generic_path_utf8(path));
    }
}

void check_zip_name_lengths(const FileInventory &inventory)
{
    for (const auto &[name, evidence] : inventory)
    {
        if (name.size() > zip16_limit)
        {
            throw std::invalid_argument("Artifact path exceeds the ZIP filename limit: " + name);
        }
    }
}

void check_zip_stage(const fs::path &root, const FileInventory &inventory, DirectoryPins *pins,
                     const std::function<void()> &checkpoint)
{
    size_t observed = 0;
    for (const auto &entry : fs::recursive_directory_iterator(root))
    {
        if (checkpoint)
        {
            checkpoint();
        }

        if (dh::legacy::value_or_throw(inspect_path(entry.path())) == PathKind::Directory)
        {
            if (pins)
            {
                dh::legacy::value_or_throw(pins->pin(entry.path()));
            }

            continue;
        }

        const auto name = generic_path_utf8(entry.path().lexically_relative(root));
        if (!inventory.contains(name))
        {
            throw std::runtime_error("Unexpected staged artifact file: " + name);
        }

        ++observed;
    }

    if (observed != inventory.size())
    {
        throw std::runtime_error("Missing staged artifact files");
    }
}

class OpenZipInput : public ZipInput
{
  public:
    OpenZipInput(const File &file, fs::path path) : file(file), path(std::move(path))
    {
    }

    void read(std::span<unsigned char> bytes) override
    {
        read_exact(file, path, bytes);
    }

    void require_end() override
    {
        require_eof(file, path);
    }

    std::string label() const override
    {
        return generic_path_utf8(path);
    }

  private:
    const File &file;
    fs::path path;
};

class StagedZipInput final : public ZipInput
{
  public:
    explicit StagedZipInput(const fs::path &path)
        : file(dh::legacy::value_or_throw(File::open(path, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING))),
          input(file, path)
    {
    }

    void read(std::span<unsigned char> bytes) override
    {
        input.read(bytes);
    }

    void require_end() override
    {
        input.require_end();
    }

    std::string label() const override
    {
        return input.label();
    }

  private:
    File file;
    OpenZipInput input;
};

class OpenZipOutput final : public ZipOutput
{
  public:
    OpenZipOutput(const File &file, const fs::path &path) : file(file), path(path)
    {
    }

    std::uint64_t position() override
    {
        return dh::legacy::value_or_throw(file_position(file, path));
    }

    void seek(std::uint64_t offset) override
    {
        dh::legacy::value_or_throw(file_position(file, path, offset));
    }

    void write(std::span<const unsigned char> bytes) override
    {
        dh::legacy::value_or_throw(
            write_bytes(file, bytes.data(), static_cast<std::uint32_t>(bytes.size()), path));
    }

    void flush() override
    {
        dh::legacy::value_or_throw(flush_file(file, path));
    }

  private:
    const File &file;
    const fs::path &path;
};

class NativeZipSources final : public ZipSources
{
  public:
    explicit NativeZipSources(fs::path stage = {}) : stage(std::move(stage))
    {
    }

    std::unique_ptr<FileHash> open_hash() const override
    {
        return open_file_hash();
    }

    std::unique_ptr<ZipInput> open(std::string_view name) const override
    {
        return std::make_unique<StagedZipInput>(stage / from_utf8(name));
    }

  private:
    fs::path stage;
};

FileEvidence read_zip(const File &input, const fs::path &path, const FileInventory &inventory,
                      const std::function<void()> &checkpoint)
{
    OpenZipInput source(input, path);
    return verify_archive_bytes(source, NativeZipSources{}, inventory, checkpoint);
}

fs::path zip_temporary_path(const fs::path &directory)
{
    std::array<unsigned char, 16> token{};
    if (BCryptGenRandom(nullptr, token.data(), static_cast<ULONG>(token.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
    {
        throw std::runtime_error("Cannot reserve a private ZIP filename");
    }

    std::string name = ".archive-";
    for (const auto byte : token)
    {
        name += lower_hex[byte >> 4];
        name += lower_hex[byte & 15];
    }

    return directory / (name + ".tmp");
}

class PrivateZip
{
  public:
    explicit PrivateZip(const fs::path &directory)
        : path(zip_temporary_path(directory)),
          file(dh::legacy::value_or_throw(
              File::open(path, GENERIC_WRITE | DELETE, FILE_SHARE_READ, CREATE_NEW)))
    {
    }

    ~PrivateZip()
    {
        if (!committed)
        {
            discard_open_file(file);
        }
    }

    void commit(const fs::path &destination)
    {
        dh::legacy::value_or_throw(rename_open_file_exclusive(file, destination));

        committed = true;
    }

    const fs::path path;
    const File file;

  private:
    bool committed = false;
};
} // namespace

void verify_archive_stage(const VerifiedProduct &product, const std::function<void()> &checkpoint)
{
    verify_artifact_tree(fs::absolute(product.stage()), {}, product.manifest().files, checkpoint);
}

FileEvidence verify_zip(const fs::path &path, const FileInventory &inventory,
                        const std::function<void()> &checkpoint)
{
    validate_inventory(inventory);
    check_zip_name_lengths(inventory);
    const auto absolute = fs::absolute(path).make_preferred();
    validate_path_component(generic_path_utf8(absolute.filename()));
    const auto pins = dh::legacy::value_or_throw(
        DirectoryPins::open(absolute.parent_path(), validate_path_component, false));
    const auto file =
        dh::legacy::value_or_throw(File::open(absolute, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING));
    return read_zip(file, absolute, inventory, checkpoint);
}

ZipExport verify_zip_export(const fs::path &path, const Manifest &manifest, const FileEvidence &expected,
                            const std::function<void()> &checkpoint)
{
    if (!std::holds_alternative<EditorBundle>(manifest.product) &&
        !std::holds_alternative<ToolBundle>(manifest.product))
    {
        throw std::invalid_argument("UGS ZIP resume requires an Editor or tool bundle");
    }

    const auto identity = content_identity(manifest);
    check_zip_name_lengths(manifest.files);
    const auto absolute = fs::absolute(path).make_preferred();
    validate_path_component(generic_path_utf8(absolute.filename()));
    const auto pins = dh::legacy::value_or_throw(
        DirectoryPins::open(absolute.parent_path(), validate_path_component, false));
    const auto file =
        dh::legacy::value_or_throw(File::open(absolute, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING));
    if (read_zip(file, absolute, manifest.files, checkpoint) != expected)
    {
        throw std::runtime_error("Retained ZIP differs from the pinned producer receipt");
    }

    return ZipExport(absolute, expected, identity, std::nullopt,
                     dh::legacy::value_or_throw(file_identity(file, absolute)));
}

ZipExport export_zip(const VerifiedProduct &product, const fs::path &directory,
                     const std::function<void()> &checkpoint)
{
    const auto &manifest = product.manifest();
    validate_manifest(manifest);
    product.verify_content_report(checkpoint);
    const auto &inventory = manifest.files;
    check_zip_name_lengths(inventory);
    const auto name =
        zip_filename(manifest.logical_name ? *manifest.logical_name
                                           : default_logical_name(manifest.product, manifest.origin));
    const auto stage_path = fs::absolute(product.stage()).make_preferred();
    const auto output_path = fs::absolute(directory).make_preferred();
    check_artifact_directories(stage_path, true);
    check_artifact_directories(output_path, false);
    auto source_pins =
        dh::legacy::value_or_throw(DirectoryPins::open(stage_path, validate_path_component, false));
    const auto stage = fs::canonical(stage_path);
    const auto output = fs::weakly_canonical(output_path);
    if (contains_path(stage, output) || contains_path(output, stage))
    {
        throw std::invalid_argument("ZIP export directory overlaps the verified artifact stage");
    }

    check_zip_stage(stage, inventory, &source_pins, checkpoint);
    const auto output_pins =
        dh::legacy::value_or_throw(DirectoryPins::open(output_path, validate_path_component));
    if (fs::canonical(output_path) != output)
    {
        throw std::invalid_argument("ZIP export directory changed during preparation");
    }

    const auto destination = output / from_utf8(name);
    if (dh::legacy::value_or_throw(inspect_path(destination)) != PathKind::Missing)
    {
        throw std::runtime_error("ZIP export already exists: " + generic_path_utf8(destination));
    }

    const auto content = identify_content(manifest);
    // Keep the incomplete file beside the export directory, on the same pinned volume.
    PrivateZip archive(output.parent_path());
    OpenZipOutput target(archive.file, archive.path);
    generate_zip(target, NativeZipSources(stage), inventory, checkpoint);
    const auto reopened = dh::legacy::value_or_throw(File::open(
        archive.path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, OPEN_EXISTING));
    const auto evidence = read_zip(reopened, archive.path, inventory, checkpoint);
    check_zip_stage(stage, inventory, nullptr, checkpoint);
    if (checkpoint)
    {
        checkpoint();
    }

    ZipExport result{destination, evidence, content,
                     manifest.strict_game ? manifest.strict_game->content_policy : std::nullopt,
                     dh::legacy::value_or_throw(file_identity(archive.file, archive.path))};
    archive.commit(destination);
    return result;
}
} // namespace dh::artifacts
