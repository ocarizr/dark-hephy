#pragma once

#include "darkhephy/artifacts/publication_provider.hpp"
#include "darkhephy/artifacts/verified_archive.hpp"
#include <utility>

namespace dh::artifacts
{
inline constexpr std::string_view receipt_filename = "receipt.json";
inline constexpr std::string_view payload_directory = "files";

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

std::filesystem::path authorize_destination(const std::filesystem::path &base,
                                            const std::filesystem::path &root, std::string_view configured);
std::filesystem::path resolve_destination(const std::filesystem::path &base,
                                          const std::filesystem::path &root, std::string_view configured);
} // namespace dh::artifacts
