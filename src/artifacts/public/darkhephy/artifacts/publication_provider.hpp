#pragma once

#include "darkhephy/artifacts/verified_product.hpp"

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
    friend Receipt publish_verified(PublicationProvider &, const PublicationRequest &,
                                    const VerifiedProduct &, const std::function<void()> &,
                                    const std::function<void()> &);

    virtual PublicationLocation commit(const PublicationRequest &request, const VerifiedProduct &product,
                                       const std::function<void()> &checkpoint) = 0;
};

Receipt publish_verified(PublicationProvider &provider, const PublicationRequest &request,
                         const VerifiedProduct &product, const std::function<void()> &checkpoint = {},
                         const std::function<void()> &before_delivery = {});
} // namespace dh::artifacts
