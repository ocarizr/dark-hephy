#include "manifest_encoding.hpp"
#include <artifacts/contracts/file_readback.hpp>
#include <limits>
#include <optional>
#include <platform_contracts/windows_files.hpp>
#include <vector>

namespace fs = std::filesystem;

namespace dh::artifacts
{
using namespace platform::windows_files;
using platform::generic_path_to_utf8;
using platform::inspect_path;
using platform::PathKind;

namespace
{
std::string encode_digest(const std::array<unsigned char, 32> &digest)
{
    std::string encoded;
    encoded.reserve(digest.size() * 2);
    for (const auto byte : digest)
    {
        encoded += lower_hex[byte >> 4];
        encoded += lower_hex[byte & 15];
    }

    return encoded;
}

class ArtifactHash final : public FileHash
{
  public:
    explicit ArtifactHash(Sha256 hash) : hash(std::move(hash))
    {
    }

    Result<void> add(std::span<const unsigned char> bytes) override
    {
        return hash.add(bytes);
    }

    Result<std::string> finish() override
    {
        auto digest = hash.finish();
        if (auto *error = digest.error_if())
        {
            return Result<std::string>::failure(std::move(*error));
        }

        return Result<std::string>::success(encode_digest(*digest.value_if()));
    }

  private:
    Sha256 hash;
};

Result<FileEvidence> stream_file(const fs::path &source, const fs::path &target,
                                 const std::function<Result<void>()> &checkpoint)
{
    auto read = File::open(source, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    if (auto *error = read.error_if())
    {
        return Result<FileEvidence>::failure(std::move(*error));
    }

    return stream_open_file(*read.value_if(), source, target, checkpoint);
}

struct CopyDestination
{
    std::optional<File> file;
    bool complete = false;

    ~CopyDestination()
    {
        if (file && !complete)
        {
            discard_open_file(*file);
        }
    }
};

} // namespace

Result<void> verify_artifact_tree(const fs::path &from, const fs::path &to, const FileInventory &files,
                                  const std::function<Result<void>()> &checkpoint)
{
    auto directories = check_artifact_directories(from, true);
    if (!directories)
    {
        return directories;
    }

    size_t observed = 0;
    std::error_code status;
    const fs::recursive_directory_iterator end;
    for (fs::recursive_directory_iterator entry(from, status); entry != end && !status;
         entry.increment(status))
    {
        auto kind = inspect_path(entry->path());
        if (auto *error = kind.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*kind.value_if() == PathKind::Directory)
        {
            continue;
        }

        const auto relative = entry->path().lexically_relative(from);
        auto name = generic_path_to_utf8(relative);
        if (auto *error = name.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        const auto expected = files.find(*name.value_if());
        if (expected == files.end())
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure, "Unexpected staged artifact file: " + *name.value_if()});
        }

        fs::path copy;
        if (!to.empty())
        {
            copy = to / relative;
            fs::create_directories(copy.parent_path(), status);
            if (status)
            {
                return Result<void>::failure(
                    path_error(ErrorCode::IoFailure, status.message(), copy.parent_path()));
            }
        }

        auto evidence = stream_file(entry->path(), copy, checkpoint);
        if (auto *error = evidence.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }

        if (*evidence.value_if() != expected->second)
        {
            return Result<void>::failure(
                {ErrorCode::DependencyFailure, "Artifact size or digest mismatch: " + *name.value_if()});
        }

        ++observed;
    }

    if (status)
    {
        return Result<void>::failure(path_error(ErrorCode::IoFailure, status.message(), from));
    }

    if (observed != files.size())
    {
        return Result<void>::failure({ErrorCode::NotFound, "Missing staged artifact files"});
    }

    return Result<void>::success();
}

Result<std::unique_ptr<FileHash>> open_file_hash()
{
    auto hash = Sha256::create();
    if (auto *error = hash.error_if())
    {
        return Result<std::unique_ptr<FileHash>>::failure(std::move(*error));
    }

    return Result<std::unique_ptr<FileHash>>::success(
        std::make_unique<ArtifactHash>(std::move(*hash.value_if())));
}

Result<FileEvidence> stream_open_file(const File &read, const fs::path &source, const fs::path &target,
                                      const std::function<Result<void>()> &checkpoint)
{
    CopyDestination write;
    if (!target.empty())
    {
        auto opened = File::open(target, GENERIC_WRITE | DELETE, 0, CREATE_NEW);
        if (auto *error = opened.error_if())
        {
            return Result<FileEvidence>::failure(std::move(*error));
        }

        write.file.emplace(std::move(*opened.value_if()));
    }

    auto hash = Sha256::create();
    if (auto *error = hash.error_if())
    {
        return Result<FileEvidence>::failure(std::move(*error));
    }

    std::vector<unsigned char> buffer(1024 * 1024);
    std::uint64_t bytes = 0;
    for (;;)
    {
        if (checkpoint)
        {
            auto ready = checkpoint();
            if (auto *error = ready.error_if())
            {
                return Result<FileEvidence>::failure(std::move(*error));
            }
        }

        auto count = read_bytes(read, source, buffer);
        if (auto *error = count.error_if())
        {
            return Result<FileEvidence>::failure(std::move(*error));
        }

        const auto length = *count.value_if();
        if (length == 0)
        {
            break;
        }

        auto hashed = hash.value_if()->add(std::span(buffer).first(length));
        if (auto *error = hashed.error_if())
        {
            return Result<FileEvidence>::failure(std::move(*error));
        }

        if (write.file)
        {
            auto written = write_bytes(*write.file, buffer.data(), length, target);
            if (auto *error = written.error_if())
            {
                return Result<FileEvidence>::failure(std::move(*error));
            }
        }

        bytes += length;
    }

    if (write.file)
    {
        auto flushed = flush_file(*write.file, target);
        if (auto *error = flushed.error_if())
        {
            return Result<FileEvidence>::failure(std::move(*error));
        }
    }

    auto digest = hash.value_if()->finish();
    if (auto *error = digest.error_if())
    {
        return Result<FileEvidence>::failure(std::move(*error));
    }

    auto evidence = Result<FileEvidence>::success(FileEvidence{bytes, encode_digest(*digest.value_if())});
    write.complete = true;
    return evidence;
}

Result<void> require_artifact_host(const char *)
{
    return Result<void>::success();
}

Result<std::string> hash_artifact_text(std::string_view contents, const char *)
{
    return sha256(contents);
}

Result<std::string> sha256(std::string_view contents)
{
    if (contents.size() > std::numeric_limits<std::uint32_t>::max())
    {
        return Result<std::string>::failure(
            {ErrorCode::InvalidInput, "SHA-256 input exceeds the supported size"});
    }

    auto hash = Sha256::create();
    if (auto *error = hash.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    ArtifactHash artifact_hash(std::move(*hash.value_if()));
    auto added =
        artifact_hash.add({reinterpret_cast<const unsigned char *>(contents.data()), contents.size()});
    if (auto *error = added.error_if())
    {
        return Result<std::string>::failure(std::move(*error));
    }

    return artifact_hash.finish();
}

Result<FileEvidence> copy_verified_file(const fs::path &source, const fs::path &target,
                                        const std::function<Result<void>()> &checkpoint)
{
    return stream_file(source, target, checkpoint);
}

Result<FileEvidence> measure(const fs::path &file, const std::function<Result<void>()> &checkpoint)
{
    std::error_code status;
    const auto absolute = fs::absolute(file, status);
    if (status)
    {
        return Result<FileEvidence>::failure(path_error(ErrorCode::IoFailure, status.message(), file));
    }

    return stream_file(absolute, {}, checkpoint);
}

} // namespace dh::artifacts
