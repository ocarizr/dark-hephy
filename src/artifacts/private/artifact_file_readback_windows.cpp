#include "artifact_evidence.hpp"
#include "artifact_manifest.hpp"
#include "darkhephy/artifacts/artifacts.hpp"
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

namespace fs = std::filesystem;

namespace dh::artifacts
{
using namespace platform::windows_files;
using platform::generic_path_utf8;
using platform::inspect_path;
using platform::PathKind;

namespace
{
class ArtifactHash final : public FileHash
{
  public:
    void add(std::span<const unsigned char> bytes) override
    {
        hash.add(bytes);
    }

    std::string finish() override
    {
        const auto digest = hash.finish();
        std::string result;
        result.reserve(digest.size() * 2);
        for (const auto byte : digest)
        {
            result += lower_hex[byte >> 4];
            result += lower_hex[byte & 15];
        }

        return result;
    }

  private:
    platform::windows_files::Sha256 hash;
};

FileEvidence stream_file(const fs::path &source, const fs::path &target,
                         const std::function<void()> &checkpoint)
{
    const File read(source, GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING);
    return stream_open_file(read, source, target, checkpoint);
}

} // namespace

void verify_artifact_tree(const fs::path &from, const fs::path &to, const FileInventory &files,
                          const std::function<void()> &checkpoint)
{
    check_artifact_directories(from, true);
    size_t observed = 0;
    for (const auto &entry : fs::recursive_directory_iterator(from))
    {
        if (inspect_path(entry.path()) == PathKind::Directory)
        {
            continue;
        }

        auto relative = entry.path().lexically_relative(from);
        const auto expected = files.find(generic_path_utf8(relative));
        if (expected == files.end())
        {
            throw std::runtime_error("Unexpected staged artifact file: " + generic_path_utf8(relative));
        }

        fs::path copy;
        if (!to.empty())
        {
            copy = to / relative;
            fs::create_directories(copy.parent_path());
        }

        if (stream_file(entry.path(), copy, checkpoint) != expected->second)
        {
            throw std::runtime_error("Artifact size or digest mismatch: " + generic_path_utf8(relative));
        }

        ++observed;
    }

    if (observed != files.size())
    {
        throw std::runtime_error("Missing staged artifact files");
    }
}

std::unique_ptr<FileHash> open_file_hash()
{
    return std::make_unique<ArtifactHash>();
}

FileEvidence stream_open_file(const File &read, const fs::path &source, const fs::path &target,
                              const std::function<void()> &checkpoint)
{
    std::optional<File> write;
    if (!target.empty())
    {
        write.emplace(target, GENERIC_WRITE, 0, CREATE_NEW);
    }

    EvidenceStream stream;
    stream.read = [&](std::span<unsigned char> buffer) { return read_bytes(read, source, buffer); };
    if (write)
    {
        stream.write = [&](std::span<const unsigned char> bytes) {
            write_bytes(*write, bytes.data(), static_cast<std::uint32_t>(bytes.size()), target);
        };
        stream.flush = [&] { flush_file(*write, target); };
    }

    ArtifactHash hash;
    return stream_evidence(stream, hash, checkpoint);
}

bool is_digest(std::string_view text)
{
    return text.size() == sha256_text_length && text.find_first_not_of(lower_hex) == std::string_view::npos;
}

void require_artifact_host(const char *message)
{
    (void)message;
}

std::string hash_artifact_text(std::string_view contents, const char *unavailable)
{
    (void)unavailable;
    return sha256(contents);
}

std::string sha256(std::string_view contents)
{
    if (contents.size() > std::numeric_limits<std::uint32_t>::max())
    {
        throw std::invalid_argument("SHA-256 input exceeds the supported size");
    }

    ArtifactHash hash;
    hash.add({reinterpret_cast<const unsigned char *>(contents.data()), contents.size()});
    return hash.finish();
}

FileEvidence copy_verified_file(const fs::path &source, const fs::path &target,
                                const std::function<void()> &checkpoint)
{
    return stream_file(source, target, checkpoint);
}

FileEvidence measure(const fs::path &file, const std::function<void()> &checkpoint)
{
    return stream_file(fs::absolute(file), {}, checkpoint);
}

} // namespace dh::artifacts
