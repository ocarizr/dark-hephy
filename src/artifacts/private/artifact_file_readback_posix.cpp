#include "artifact_manifest.hpp"
#include <stdexcept>

namespace dh::artifacts
{
bool is_digest(std::string_view text)
{
    return text.size() == sha256_text_length && text.find_first_not_of(lower_hex) == std::string_view::npos;
}

void require_artifact_host(const char *message)
{
    throw std::runtime_error(message);
}

std::string hash_artifact_text(std::string_view contents, const char *unavailable)
{
    (void)contents;
    throw std::runtime_error(unavailable);
}

FileEvidence measure(const fs::path &file, const std::function<void()> &checkpoint)
{
    (void)file;
    (void)checkpoint;
    throw std::runtime_error("Verified package evidence is unavailable on this host");
}

} // namespace dh::artifacts
