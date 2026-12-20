#include "darkhephy/directory/directory_provider.hpp"
#include <stdexcept>

namespace dh::artifacts
{
PublicationLocation DirectoryProvider::commit(const PublicationRequest &request,
                                              const VerifiedProduct &product,
                                              const std::function<void()> &checkpoint)
{
    (void)destination;
    (void)request;
    (void)product;
    (void)checkpoint;
    throw std::runtime_error("Verified directory publication is unavailable on this host");
}
} // namespace dh::artifacts
