#include "darkhephy/http/http_provider.hpp"
#include <stdexcept>

namespace dh::artifacts
{
PublicationLocation HttpProvider::commit(const PublicationRequest &request, const VerifiedProduct &product,
                                         const std::function<void()> &checkpoint)
{
    (void)archive;
    (void)allow_loopback_fixture;
    (void)request;
    (void)product;
    (void)checkpoint;
    throw std::runtime_error("HTTP artifact publication requires Windows");
}
} // namespace dh::artifacts
