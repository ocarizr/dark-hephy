#pragma once

#include <artifacts/verified_product.hpp>

namespace dh::artifacts
{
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
    friend Result<Receipt> publish_verified(PublicationProvider &, const PublicationRequest &,
                                            const VerifiedProduct &, const std::function<Result<void>()> &,
                                            const std::function<Result<void>()> &);

    virtual Result<PublicationLocation> commit(const PublicationRequest &request,
                                               const VerifiedProduct &product,
                                               const std::function<dh::Result<void>()> &checkpoint) = 0;
};

Result<Receipt> publish_verified(PublicationProvider &provider, const PublicationRequest &request,
                                 const VerifiedProduct &product,
                                 const std::function<dh::Result<void>()> &checkpoint = {},
                                 const std::function<Result<void>()> &before_delivery = {});
} // namespace dh::artifacts
