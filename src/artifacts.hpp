#pragma once

#include "artifact_options.hpp"
#include "build.hpp"
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace dh::unreal_detail
{
class StrictPackageVerification;
class EditorBundleVerification;
class UgsApplicationVerification;
} // namespace dh::unreal_detail

namespace dh::artifacts
{
namespace testing
{
struct ProductFixture;
}

inline constexpr std::string_view receipt_filename = "receipt.json";
inline constexpr std::string_view payload_directory = "files";

struct GamePackage
{
    build::BuildRole role;
    bool operator==(const GamePackage &) const = default;
};

struct EditorBundle
{
    bool operator==(const EditorBundle &) const = default;
};

struct ToolBundle
{
    bool operator==(const ToolBundle &) const = default;
};

using ProductDescriptor = std::variant<GamePackage, EditorBundle, ToolBundle>;

enum class SourceProvider
{
    Git,
    Perforce,
};

std::string_view source_provider_name(SourceProvider provider);
std::string_view product_name(const ProductDescriptor &product);

struct Origin
{
    std::optional<std::string> project{};
    std::optional<build::Identity> build{};
    std::optional<std::string> engine_revision{};
    std::optional<SourceProvider> source_provider{};
    std::optional<std::string> source_revision{};
    std::optional<std::int64_t> source_changelist{};
    std::optional<std::int64_t> source_code_changelist{};
    std::optional<std::int64_t> engine_import_changelist{};
    std::optional<std::string> engine_import_sha256{};
    std::optional<std::int64_t> engine_build_changelist{};
    std::optional<std::int64_t> stream_changelist{};
    std::optional<std::int64_t> editor_code_changelist{};
    std::optional<std::string> editor_stream_sha256{};
    std::optional<std::string> editor_inputs_sha256{};
};

std::string default_logical_name(const ProductDescriptor &product, const Origin &origin);
void validate_logical_name(std::string_view name);

struct FileEvidence
{
    std::uint64_t bytes;
    std::string sha256;
    bool operator==(const FileEvidence &) const = default;
};

using FileInventory = std::map<std::string, FileEvidence, std::less<>>;

struct ContentQualification
{
    std::string report_sha256;
    size_t warnings;
    size_t explained_unexpected;
    bool operator==(const ContentQualification &) const = default;
};

std::string content_qualification_json(const ContentQualification &qualification);

struct StrictGameQualification
{
    std::vector<std::string> scenes;
    std::optional<std::string> boot_scene;
    PackageContainer container = PackageContainer::Pak;
    std::optional<ContentQualification> content_policy{};
};

struct Manifest
{
    ProductDescriptor product;
    Origin origin;
    FileInventory files;
    std::optional<StrictGameQualification> strict_game{};
    std::optional<std::string> logical_name{};
};

struct ContentIdentity
{
    std::string sha256;
    bool operator==(const ContentIdentity &) const = default;
};

void validate_manifest(const Manifest &manifest);
ContentIdentity content_identity(const Manifest &manifest);

// Product-specific verifiers issue this only after qualifying the staged product.
class VerifiedProduct
{
  public:
    const Manifest &manifest() const;
    const std::filesystem::path &stage() const;
    void verify_content_report(const std::function<void()> &checkpoint = {}) const;

  private:
    friend class dh::unreal_detail::StrictPackageVerification;
    friend class dh::unreal_detail::EditorBundleVerification;
    friend class dh::unreal_detail::UgsApplicationVerification;
    friend class DirectoryProvider;
    friend struct testing::ProductFixture;

    VerifiedProduct(Manifest manifest, std::filesystem::path stage, bool legacy_schema1,
                    std::filesystem::path content_report);

    Manifest evidence;
    std::filesystem::path stage_path;
    std::filesystem::path content_report;
    bool legacy_schema1;
};

inline constexpr std::string_view zip_export_directory = "exports";
std::string zip_filename(std::string_view stem);

class ZipExport
{
  public:
    const std::filesystem::path path;
    const FileEvidence archive;
    const ContentIdentity content;
    const std::optional<ContentQualification> content_policy;

  private:
    friend class DirectoryProvider;
    friend ZipExport export_zip(const VerifiedProduct &, const std::filesystem::path &,
                                const std::function<void()> &);
    friend ZipExport verify_zip_export(const std::filesystem::path &, const Manifest &, const FileEvidence &,
                                       const std::function<void()> &);

    ZipExport(std::filesystem::path path, FileEvidence archive, ContentIdentity content,
              std::optional<ContentQualification> content_policy, std::array<std::uint32_t, 3> file_identity)
        : path(std::move(path)), archive(std::move(archive)), content(std::move(content)),
          content_policy(std::move(content_policy)), file_identity(file_identity)
    {
    }

    std::array<std::uint32_t, 3> file_identity;
};

// Verifies the stored ZIP dialect produced by export_zip against an independent inventory.
FileEvidence verify_zip(const std::filesystem::path &path, const FileInventory &inventory,
                        const std::function<void()> &checkpoint = {});
ZipExport export_zip(const VerifiedProduct &product, const std::filesystem::path &directory,
                     const std::function<void()> &checkpoint = {});
ZipExport verify_zip_export(const std::filesystem::path &path, const Manifest &manifest,
                            const FileEvidence &expected, const std::function<void()> &checkpoint = {});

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

ArchiveVersion editor_archive_version(const Manifest &manifest, const ZipExport &archive);

ArchiveVersion editor_archive_version(const VerifiedEditorArchive &archive,
                                      const std::function<void()> &checkpoint = {});
EditorArchiveDecision archive_update(const ArchiveVersion &candidate,
                                     const std::optional<ArchiveVersion> &previous);

EditorArchiveDecision editor_archive_update(const VerifiedEditorArchive &candidate,
                                            const std::optional<VerifiedEditorArchive> &previous,
                                            const std::function<void()> &checkpoint = {});

struct PublicationRequest
{
    std::string store;
    ProductDescriptor product;
    build::Identity planned_build;
    std::optional<std::string> logical_name{};
    std::optional<ArchivePublication> archive{};
    bool operator==(const PublicationRequest &) const = default;
};

struct PublicationLocation
{
    std::string key;
    std::string reference;
    bool export_cleanup_pending = false;
};

struct Receipt
{
    ContentIdentity content;
    PublicationLocation location;
};

class PublicationProvider
{
  public:
    virtual ~PublicationProvider() = default;

  private:
    friend Receipt publish_verified(PublicationProvider &, const PublicationRequest &,
                                    const VerifiedProduct &, const std::function<void()> &);

    virtual PublicationLocation commit(const PublicationRequest &request, const VerifiedProduct &product,
                                       const std::function<void()> &checkpoint) = 0;
};

class DirectoryProvider final : public PublicationProvider
{
  public:
    explicit DirectoryProvider(std::filesystem::path destination, const ZipExport *archive = nullptr)
        : destination(std::move(destination)), archive(archive)
    {
    }

  private:
    PublicationLocation commit(const PublicationRequest &request, const VerifiedProduct &product,
                               const std::function<void()> &checkpoint) override;

    PublicationLocation commit_archive(const PublicationRequest &request, const VerifiedProduct &product,
                                       const std::function<void()> &checkpoint);
    std::filesystem::path destination;
    const ZipExport *archive;
};

struct HttpPublication
{
    HttpOptions options;
    std::filesystem::path receipt_root;
    std::string metadata;
    bool idempotency = false;
};

class HttpProvider final : public PublicationProvider
{
  public:
    using Bearer = std::function<void(const std::function<void(std::wstring_view)> &)>;

    HttpProvider(HttpPublication settings, const ZipExport &archive, Bearer bearer = {},
                 bool allow_loopback_fixture = false)
        : settings(std::move(settings)), archive(archive), bearer(std::move(bearer)),
          allow_loopback_fixture(allow_loopback_fixture)
    {
    }

  private:
    PublicationLocation commit(const PublicationRequest &request, const VerifiedProduct &product,
                               const std::function<void()> &checkpoint) override;

    HttpPublication settings;
    const ZipExport &archive;
    Bearer bearer;
    bool allow_loopback_fixture;
};

Receipt publish_verified(PublicationProvider &provider, const PublicationRequest &request,
                         const VerifiedProduct &product, const std::function<void()> &checkpoint = {});

std::string json_string(std::string_view value);
std::string identity_json(const build::Identity &identity);
std::string editor_bundle_receipt(const VerifiedProduct &product, const ZipExport &archive);
std::filesystem::path authorize_destination(const std::filesystem::path &base,
                                            const std::filesystem::path &root, std::string_view configured);
std::filesystem::path resolve_destination(const std::filesystem::path &base,
                                          const std::filesystem::path &root, std::string_view configured);
bool contains_path(const std::filesystem::path &root, const std::filesystem::path &candidate);
bool contains_physical_path(const std::filesystem::path &root, const std::filesystem::path &candidate);
void validate_path_component(std::string_view component);
#ifdef _WIN32
std::string sha256(std::string_view contents);
FileEvidence copy_verified_file(const std::filesystem::path &source, const std::filesystem::path &target,
                                const std::function<void()> &checkpoint);
#endif
FileEvidence measure(const std::filesystem::path &file, const std::function<void()> &checkpoint = {});
} // namespace dh::artifacts
