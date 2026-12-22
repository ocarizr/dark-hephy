#pragma once

#include <artifacts/models/publication_options.hpp>
#include <filesystem>
#include <functional>

namespace dh::artifacts
{
using PublicationBearer = std::function<void(const std::function<void(std::wstring_view)> &)>;

struct HttpPublication
{
    HttpOptions options;
    std::filesystem::path receipt_root;
    std::string metadata;
    bool idempotency = false;
};

} // namespace dh::artifacts
