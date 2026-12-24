#pragma once

#include <artifacts/contracts/http_publication.hpp>
#include <artifacts/publication_provider.hpp>
#include <artifacts/verified_archive.hpp>
#include <utility>

namespace dh::artifacts
{
class HttpProvider final : public PublicationProvider
{
  public:
    HttpProvider(HttpPublication settings, const ZipExport &archive, PublicationBearer bearer = {},
                 bool allow_loopback_fixture = false)
        : settings(std::move(settings)), archive(archive), bearer(std::move(bearer)),
          allow_loopback_fixture(allow_loopback_fixture)
    {
    }

  private:
    Result<PublicationLocation> commit(const PublicationRequest &request, const VerifiedProduct &product,
                                       const std::function<dh::Result<void>()> &checkpoint) override;

    HttpPublication settings;
    const ZipExport &archive;
    PublicationBearer bearer;
    bool allow_loopback_fixture;
};

} // namespace dh::artifacts
