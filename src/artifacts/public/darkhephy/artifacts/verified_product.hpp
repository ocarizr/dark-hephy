#pragma once

#include "darkhephy/artifacts/artifact_file_evidence.hpp"
#include "darkhephy/artifacts/artifact_products.hpp"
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

    bool allows_legacy_directory_replay() const;

  private:
    friend class dh::unreal_detail::StrictPackageVerification;
    friend class dh::unreal_detail::EditorBundleVerification;
    friend class dh::unreal_detail::UgsApplicationVerification;
    friend struct testing::ProductFixture;

    VerifiedProduct(Manifest manifest, std::filesystem::path stage, bool legacy_schema1,
                    std::filesystem::path content_report);

    Manifest evidence;
    std::filesystem::path stage_path;
    std::filesystem::path content_report;
    bool legacy_schema1;
};
} // namespace dh::artifacts
