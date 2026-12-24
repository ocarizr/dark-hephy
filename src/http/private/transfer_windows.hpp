#pragma once

#include <http/provider.hpp>

namespace dh::platform::windows_files
{
class File;
}

namespace dh::artifacts::http_detail
{
using platform::windows_files::File;

enum class HttpOutcome
{
    Confirmed,
    Transient,
    Rejected,
    InvalidConfirmation,
};

struct HttpWireBody
{
    std::string type;
    std::string prefix{};
    std::string suffix{};
    std::string disposition{};
    bool base64 = false;

    std::uint64_t size(std::uint64_t bytes) const
    {
        return prefix.size() + (base64 ? ((bytes + 2) / 3) * 4 : bytes) + suffix.size();
    }
};

inline constexpr std::string_view report_digest_header = "x-darkhephy-content-report-sha256";

HttpWireBody make_http_body(const HttpPublication &settings, std::string_view filename, std::string_view key);
Result<HttpOutcome> send_http(const HttpPublication &settings, const File &source,
                              const FileEvidence &evidence,
                              const std::optional<ContentQualification> &content_policy,
                              const HttpWireBody &body, const std::string &key, std::wstring_view token,
                              const std::function<dh::Result<void>()> &checkpoint,
                              const std::function<Result<void>()> &mark_pending);
} // namespace dh::artifacts::http_detail
