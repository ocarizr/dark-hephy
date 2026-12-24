#pragma once

#include <array>
#include <artifacts/verified_product.hpp>
#include <utility>

namespace dh::artifacts
{
class ZipExport
{
  public:
    const std::filesystem::path path;
    const FileEvidence archive;
    const ContentIdentity content;
    const std::optional<ContentQualification> content_policy;

    bool matches_file_identity(const std::array<std::uint32_t, 3> &identity) const
    {
        return file_identity == identity;
    }

  private:
    friend class ZipExportAccess;

    ZipExport(std::filesystem::path path, FileEvidence archive, ContentIdentity content,
              std::optional<ContentQualification> content_policy, std::array<std::uint32_t, 3> file_identity)
        : path(std::move(path)), archive(std::move(archive)), content(std::move(content)),
          content_policy(std::move(content_policy)), file_identity(file_identity)
    {
    }

    std::array<std::uint32_t, 3> file_identity;
};

// Verifies the stored ZIP dialect produced by export_zip against an independent inventory.
Result<FileEvidence> verify_zip(const std::filesystem::path &path, const FileInventory &inventory,
                                const std::function<dh::Result<void>()> &checkpoint = {});
Result<ZipExport> export_zip(const VerifiedProduct &product, const std::filesystem::path &directory,
                             const std::function<dh::Result<void>()> &checkpoint = {});
Result<ZipExport> export_tool_zip(Manifest manifest, const std::filesystem::path &stage,
                                  const std::filesystem::path &directory,
                                  const std::function<dh::Result<void>()> &checkpoint);
Result<ZipExport> verify_zip_export(const std::filesystem::path &path, const Manifest &manifest,
                                    const FileEvidence &expected,
                                    const std::function<dh::Result<void>()> &checkpoint = {});

struct VerifiedEditorArchive
{
    const VerifiedProduct &product;
    const ZipExport &archive;
};

enum class EditorArchiveDecision
{
    Publish,
    Reuse,
};

struct ArchiveVersion
{
    std::int64_t code_change;
    std::optional<std::int64_t> project_change;
    std::string channel_sha256;
    std::string inputs_sha256;
    bool operator==(const ArchiveVersion &) const = default;
};

Result<Origin> editor_origin(const std::filesystem::path &relative, build::Identity identity,
                             const EditorSourceEvidence &source, std::optional<std::string> revision,
                             std::optional<std::int64_t> change, std::optional<std::int64_t> code,
                             std::int64_t stream);

Result<ArchiveVersion> editor_archive_version(const Manifest &manifest, const ZipExport &archive);

Result<ArchiveVersion> editor_archive_version(const VerifiedEditorArchive &archive,
                                              const std::function<dh::Result<void>()> &checkpoint = {});
Result<EditorArchiveDecision> archive_update(const ArchiveVersion &candidate,
                                             const std::optional<ArchiveVersion> &previous);

Result<EditorArchiveDecision> editor_archive_update(const VerifiedEditorArchive &candidate,
                                                    const std::optional<VerifiedEditorArchive> &previous,
                                                    const std::function<dh::Result<void>()> &checkpoint = {});

Result<std::string> editor_bundle_receipt(const VerifiedProduct &product, const ZipExport &archive);
} // namespace dh::artifacts
