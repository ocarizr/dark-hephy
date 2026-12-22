#include "manifest_encoding.hpp"
#include <stdexcept>

namespace dh::artifacts
{
void require_artifact_host(const char *message)
{
    throw std::runtime_error(message);
}

std::string hash_artifact_text(std::string_view contents, const char *unavailable)
{
    (void)contents;
    throw std::runtime_error(unavailable);
}

FileEvidence measure(const std::filesystem::path &file, const std::function<void()> &checkpoint)
{
    (void)file;
    (void)checkpoint;
    throw std::runtime_error("Verified package evidence is unavailable on this host");
}

} // namespace dh::artifacts
