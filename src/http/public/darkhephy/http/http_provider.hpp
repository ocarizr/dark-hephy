#pragma once

#include "darkhephy/artifacts/contracts/http_publication.hpp"
#include "darkhephy/artifacts/publication_provider.hpp"
#include "darkhephy/artifacts/verified_archive.hpp"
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
    PublicationLocation commit(const PublicationRequest &request, const VerifiedProduct &product,
                               const std::function<void()> &checkpoint) override;

    HttpPublication settings;
    const ZipExport &archive;
    PublicationBearer bearer;
    bool allow_loopback_fixture;
};

} // namespace dh::artifacts
