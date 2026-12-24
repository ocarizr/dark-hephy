#include "zip_io.hpp"
#include <platform_contracts/paths.hpp>
#include <platform_contracts/windows_files.hpp>

namespace fs = std::filesystem;

namespace dh::artifacts
{
using namespace platform::windows_files;
using platform::generic_path_to_utf8;

namespace
{
Result<void> read_exact(const File &file, const fs::path &path, std::span<unsigned char> bytes)
{
    auto count = read_zip_bytes(file, path, bytes);
    if (auto *error = count.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*count.value_if() != bytes.size())
    {
        return Result<void>::failure(
            path_error(ErrorCode::IoFailure, "Truncated ZIP data or staged input", path));
    }

    return Result<void>::success();
}

Result<void> require_eof(const File &file, const fs::path &path)
{
    std::array<unsigned char, 1> extra{};
    auto count = read_zip_bytes(file, path, extra);
    if (auto *error = count.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (*count.value_if() != 0)
    {
        return Result<void>::failure(
            path_error(ErrorCode::IoFailure, "Unexpected trailing ZIP data or staged input", path));
    }

    return Result<void>::success();
}

class OpenZipInput : public ZipInput
{
  public:
    OpenZipInput(const File &file, const fs::path &path) : file(file), path(path)
    {
    }

    Result<void> read(std::span<unsigned char> bytes) override
    {
        return read_exact(file, path, bytes);
    }

    Result<void> require_end() override
    {
        return require_eof(file, path);
    }

    std::string label() const override
    {
        auto text = generic_path_to_utf8(path);
        return text ? std::move(*text.value_if()) : "(unavailable path)";
    }

  private:
    const File &file;
    fs::path path;
};

class StagedZipInput final : public ZipInput
{
  public:
    StagedZipInput(File file, const fs::path &path) : file(std::move(file)), input(this->file, path)
    {
    }

    Result<void> read(std::span<unsigned char> bytes) override
    {
        return input.read(bytes);
    }

    Result<void> require_end() override
    {
        return input.require_end();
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

    Result<std::uint64_t> position() override
    {
        return file_position(file, path);
    }

    Result<void> seek(std::uint64_t offset) override
    {
        auto sought = file_position(file, path, offset);
        if (auto *error = sought.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        return Result<void>::success();
    }

    Result<void> write(std::span<const unsigned char> bytes) override
    {
        return write_bytes(file, bytes.data(), static_cast<std::uint32_t>(bytes.size()), path);
    }

    Result<void> flush() override
    {
        return flush_file(file, path);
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

    Result<std::unique_ptr<FileHash>> open_hash() const override
    {
        return open_file_hash();
    }

    Result<std::unique_ptr<ZipInput>> open(std::string_view name) const override
    {
        auto decoded = platform::path_from_utf8(name);
        if (auto *error = decoded.error_if())
        {
            return Result<std::unique_ptr<ZipInput>>::failure(std::move(*error));
        }

        const auto path = stage / *decoded.value_if();
        auto file = File::open(path, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
        if (auto *error = file.error_if())
        {
            return Result<std::unique_ptr<ZipInput>>::failure(std::move(*error));
        }

        return Result<std::unique_ptr<ZipInput>>::success(
            std::make_unique<StagedZipInput>(std::move(*file.value_if()), path));
    }

  private:
    fs::path stage;
};

} // namespace

Result<FileEvidence> read_zip(const File &input, const fs::path &path, const FileInventory &inventory,
                              const std::function<Result<void>()> &checkpoint)
{
    OpenZipInput source(input, path);
    return verify_archive_bytes(source, NativeZipSources{}, inventory, checkpoint);
}

Result<FileEvidence> write_zip(const File &file, const fs::path &path, const fs::path &stage,
                               const FileInventory &inventory,
                               const std::function<Result<void>()> &checkpoint)
{
    OpenZipOutput target(file, path);
    auto generated = generate_zip(target, NativeZipSources(stage), inventory, checkpoint);
    if (auto *error = generated.error_if())
    {
        return Result<FileEvidence>::failure(std::move(*error));
    }

    auto reopened =
        File::open(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, OPEN_EXISTING);
    if (auto *error = reopened.error_if())
    {
        return Result<FileEvidence>::failure(std::move(*error));
    }

    return read_zip(*reopened.value_if(), path, inventory, checkpoint);
}
} // namespace dh::artifacts
