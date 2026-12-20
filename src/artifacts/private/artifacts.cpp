#include "darkhephy/artifacts/artifacts.hpp"
#include "artifact_manifest.hpp"
#include "artifact_publication_stage.hpp"
#include "artifact_zip_io.hpp"
#include "darkhephy/platform_contracts/legacy/paths.hpp"
#include "darkhephy/platform_contracts/windows_files.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <darkhephy/platform_contracts/effects.hpp>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <vector>

#ifdef _WIN32
#endif

namespace fs = std::filesystem;

namespace dh::artifacts
{
#ifdef _WIN32
using namespace platform::windows_files;
using platform::generic_path_utf8;
using platform::inspect_path;
using platform::PathKind;
#endif

namespace
{
struct LessPath
{
    bool operator()(const fs::path &left, const fs::path &right) const
    {
#ifdef _WIN32
        return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_LESS_THAN;
#else
        return left < right;
#endif
    }
};

void validate_inventory_paths(const FileInventory &files)
{
    if (files.empty())
    {
        throw std::invalid_argument("Artifact manifest has no files");
    }

    // Remember the original spelling of directory prefixes as well as files.
    std::map<fs::path, bool, LessPath> entries;
    for (const auto &[name, evidence] : files)
    {
        if (evidence.sha256.size() != sha256_bytes * 2 ||
            evidence.sha256.find_first_not_of(lower_hex) != std::string::npos)
        {
            throw std::invalid_argument("Invalid staged SHA-256 evidence: " + name);
        }

        fs::path prefix;
        std::string_view rest = name;
        for (;;)
        {
            const auto slash = rest.find('/');
            const auto component = rest.substr(0, slash);
            validate_path_component(component);
            prefix /= from_utf8(component);
            const bool file = slash == std::string_view::npos;
            const auto [entry, fresh] = entries.emplace(prefix, file);
            if (!fresh && (file || entry->second || entry->first.native() != prefix.native()))
            {
                throw std::invalid_argument("Colliding artifact manifest paths: " + name);
            }

            if (file)
            {
                break;
            }

            rest.remove_prefix(slash + 1);
        }
    }
}
#ifdef _WIN32

std::uint64_t file_position(const File &file, const fs::path &path, DWORD origin = FILE_CURRENT,
                            std::uint64_t offset = 0)
{
    LARGE_INTEGER result{};
    if (offset > static_cast<std::uint64_t>(std::numeric_limits<LONGLONG>::max()) ||
        !SetFilePointerEx(file.get(), LARGE_INTEGER{.QuadPart = static_cast<LONGLONG>(offset)}, &result,
                          origin))
    {
        windows_error("Cannot seek ZIP file", path);
    }

    return static_cast<std::uint64_t>(result.QuadPart);
}

DWORD read_zip_bytes(const File &file, const fs::path &path, std::span<unsigned char> bytes)
{
    DWORD count = 0;
    if (!ReadFile(file.get(), bytes.data(), static_cast<DWORD>(bytes.size()), &count, nullptr))
    {
        windows_error("Cannot read ZIP data", path);
    }

    return count;
}

void read_exact(const File &file, const fs::path &path, std::span<unsigned char> bytes)
{
    if (read_zip_bytes(file, path, bytes) != bytes.size())
    {
        throw std::runtime_error("Truncated ZIP data or staged input: " + generic_path_utf8(path));
    }
}

void require_eof(const File &file, const fs::path &path)
{
    std::array<unsigned char, 1> extra{};
    if (read_zip_bytes(file, path, extra) != 0)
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

        if (inspect_path(entry.path()) == PathKind::Directory)
        {
            if (pins)
            {
                pins->pin(entry.path());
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
        : file(path, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING), input(file, path)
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
        return file_position(file, path);
    }

    void seek(std::uint64_t offset) override
    {
        file_position(file, path, FILE_BEGIN, offset);
    }

    void write(std::span<const unsigned char> bytes) override
    {
        write_bytes(file, bytes.data(), static_cast<std::uint32_t>(bytes.size()), path);
    }

    void flush() override
    {
        flush_file(file, path);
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
        : path(zip_temporary_path(directory)), file(path, GENERIC_WRITE | DELETE, FILE_SHARE_READ, CREATE_NEW)
    {
    }

    ~PrivateZip()
    {
        if (!committed)
        {
            FILE_DISPOSITION_INFO remove{TRUE};
            SetFileInformationByHandle(file.get(), FileDispositionInfo, &remove, sizeof(remove));
        }
    }

    void commit(const fs::path &destination)
    {
        const auto target = platform::native_path_for_io(destination).native();
        const auto bytes = target.size() * sizeof(wchar_t);
        std::vector<unsigned char> storage(sizeof(FILE_RENAME_INFO) + bytes);
        auto *rename = reinterpret_cast<FILE_RENAME_INFO *>(storage.data());
        rename->ReplaceIfExists = FALSE;
        rename->RootDirectory = nullptr;
        rename->FileNameLength = static_cast<DWORD>(bytes);
        std::memcpy(rename->FileName, target.data(), bytes);

        if (!SetFileInformationByHandle(file.get(), FileRenameInfo, rename,
                                        static_cast<DWORD>(storage.size())))
        {
            windows_error("Cannot commit ZIP export without replacement", destination);
        }

        committed = true;
    }

    const fs::path path;
    const File file;

  private:
    bool committed = false;
};

#endif
} // namespace

void validate_inventory(const FileInventory &inventory)
{
    validate_inventory_paths(inventory);
}

void verify_archive_stage(const VerifiedProduct &product, const std::function<void()> &checkpoint)
{
#ifdef _WIN32
    verify_artifact_tree(fs::absolute(product.stage()), {}, product.manifest().files, checkpoint);
#else
    (void)product;
    (void)checkpoint;
#endif
}

FileEvidence verify_zip(const fs::path &path, const FileInventory &inventory,
                        const std::function<void()> &checkpoint)
{
#ifdef _WIN32
    validate_inventory_paths(inventory);
    check_zip_name_lengths(inventory);
    const auto absolute = fs::absolute(path).make_preferred();
    validate_path_component(generic_path_utf8(absolute.filename()));
    const DirectoryPins pins(absolute.parent_path(), validate_path_component, false);
    const File file(absolute, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    return read_zip(file, absolute, inventory, checkpoint);
#else
    (void)path;
    (void)inventory;
    (void)checkpoint;
    throw std::runtime_error("Verified ZIP export requires Windows");
#endif
}

ZipExport verify_zip_export(const fs::path &path, const Manifest &manifest, const FileEvidence &expected,
                            const std::function<void()> &checkpoint)
{
#ifdef _WIN32
    if (!std::holds_alternative<EditorBundle>(manifest.product) &&
        !std::holds_alternative<ToolBundle>(manifest.product))
    {
        throw std::invalid_argument("UGS ZIP resume requires an Editor or tool bundle");
    }

    const auto identity = content_identity(manifest);
    check_zip_name_lengths(manifest.files);
    const auto absolute = fs::absolute(path).make_preferred();
    validate_path_component(generic_path_utf8(absolute.filename()));
    const DirectoryPins pins(absolute.parent_path(), validate_path_component, false);
    const File file(absolute, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    if (read_zip(file, absolute, manifest.files, checkpoint) != expected)
    {
        throw std::runtime_error("Retained ZIP differs from the pinned producer receipt");
    }

    return ZipExport(absolute, expected, identity, std::nullopt, file_identity(file, absolute));
#else
    (void)path;
    (void)manifest;
    (void)expected;
    (void)checkpoint;
    throw std::runtime_error("Verified ZIP reuse requires Windows");
#endif
}

ZipExport export_zip(const VerifiedProduct &product, const fs::path &directory,
                     const std::function<void()> &checkpoint)
{
#ifdef _WIN32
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
    DirectoryPins source_pins(stage_path, validate_path_component, false);
    const auto stage = fs::canonical(stage_path);
    const auto output = fs::weakly_canonical(output_path);
    if (contains_path(stage, output) || contains_path(output, stage))
    {
        throw std::invalid_argument("ZIP export directory overlaps the verified artifact stage");
    }

    check_zip_stage(stage, inventory, &source_pins, checkpoint);
    const DirectoryPins output_pins(output_path, validate_path_component);
    if (fs::canonical(output_path) != output)
    {
        throw std::invalid_argument("ZIP export directory changed during preparation");
    }

    const auto destination = output / from_utf8(name);
    if (inspect_path(destination) != PathKind::Missing)
    {
        throw std::runtime_error("ZIP export already exists: " + generic_path_utf8(destination));
    }

    const auto content = identify_content(manifest);
    // Keep the incomplete file beside the export directory, on the same pinned volume.
    PrivateZip archive(output.parent_path());
    OpenZipOutput target(archive.file, archive.path);
    generate_zip(target, NativeZipSources(stage), inventory, checkpoint);
    const File reopened(archive.path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        OPEN_EXISTING);
    const auto evidence = read_zip(reopened, archive.path, inventory, checkpoint);
    check_zip_stage(stage, inventory, nullptr, checkpoint);
    if (checkpoint)
    {
        checkpoint();
    }

    ZipExport result{destination, evidence, content,
                     manifest.strict_game ? manifest.strict_game->content_policy : std::nullopt,
                     file_identity(archive.file, archive.path)};
    archive.commit(destination);
    return result;
#else
    (void)product;
    (void)directory;
    (void)checkpoint;
    throw std::runtime_error("Verified ZIP export requires Windows");
#endif
}

} // namespace dh::artifacts
