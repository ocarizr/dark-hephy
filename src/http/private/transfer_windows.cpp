#include "transfer_windows.hpp"
#include <artifacts/contracts/file_readback.hpp>
#include <models/json.hpp>
#include <platform_contracts/windows_files.hpp>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#include <algorithm>
#include <limits>
#include <thread>

namespace fs = std::filesystem;

namespace dh::artifacts::http_detail
{
using namespace platform::windows_files;
constexpr auto http_call_timeout_ms = 15000;
constexpr auto http_attempt_timeout = std::chrono::minutes(30);
constexpr size_t http_buffer_size = 192 * 1024; // Divisible by three for streaming base64.

std::wstring ascii_wide(std::string_view value)
{
    return {value.begin(), value.end()};
}

class HttpHandle
{
  public:
    explicit HttpHandle(HINTERNET value) : handle(value)
    {
    }

    ~HttpHandle()
    {
        if (handle)
        {
            WinHttpCloseHandle(handle);
        }
    }

    HttpHandle(const HttpHandle &) = delete;
    HttpHandle &operator=(const HttpHandle &) = delete;

    HINTERNET get() const
    {
        return handle;
    }

  private:
    HINTERNET handle;
};

HttpOutcome transport_error()
{
    switch (GetLastError())
    {
    case ERROR_WINHTTP_TIMEOUT:
    case ERROR_WINHTTP_CONNECTION_ERROR:
    case ERROR_WINHTTP_CANNOT_CONNECT:
    case ERROR_WINHTTP_NAME_NOT_RESOLVED:
    case ERROR_WINHTTP_RESEND_REQUEST:
    case ERROR_WINHTTP_INVALID_SERVER_RESPONSE:
    case ERROR_NETNAME_DELETED:
    case ERROR_CONNECTION_ABORTED:
        return HttpOutcome::Transient;
    default:
        return HttpOutcome::Rejected;
    }
}

Result<void> add_header(const HttpHandle &request, const std::wstring &line)
{
    if (!WinHttpAddRequestHeaders(request.get(), line.c_str(), static_cast<DWORD>(line.size()),
                                  WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE))
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Cannot set HTTP publication headers"});
    }

    return Result<void>::success();
}

bool confirmed_header(const HttpHandle &request, std::string_view name, std::string_view expected)
{
    std::array<wchar_t, 128> value{};
    auto size = static_cast<DWORD>(sizeof(value));
    DWORD index = 0;
    const auto header = ascii_wide(name);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_CUSTOM, header.c_str(), value.data(), &size,
                             &index) ||
        std::wstring_view(value.data()) != ascii_wide(expected))
    {
        return false;
    }

    size = static_cast<DWORD>(sizeof(value));
    return !WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_CUSTOM, header.c_str(), value.data(), &size,
                                &index) &&
           GetLastError() == ERROR_WINHTTP_HEADER_NOT_FOUND;
}

std::string attachment_header(std::string_view filename)
{
    constexpr std::string_view upper_hex = "0123456789ABCDEF";
    std::string result = "Content-Disposition: attachment; filename*=UTF-8''";
    for (const unsigned char byte : filename)
    {
        if (http_name_characters.find(static_cast<char>(byte)) != std::string_view::npos || byte == '.')
        {
            result += static_cast<char>(byte);
        }
        else
        {
            result += '%';
            result += upper_hex[byte >> 4];
            result += upper_hex[byte & 15];
        }
    }

    return result;
}

HttpWireBody make_http_body(const HttpPublication &settings, std::string_view filename, std::string_view key)
{
    const auto &options = settings.options;
    if (options.file_field.empty())
    {
        return {"application/zip", {}, {}, attachment_header(filename)};
    }

    if (options.json)
    {
        auto start = settings.metadata.substr(0, settings.metadata.size() - 1);
        if (start.size() > 1)
        {
            start += ',';
        }

        return {"application/json", start + json_string(options.file_field) + ":\"", "\"}",
                attachment_header(filename), true};
    }

    const auto boundary = "darkhephy-" + std::string(key.substr(0, 48));
    const auto part = "--" + boundary + "\r\nContent-Disposition: form-data; name=\"";
    return {"multipart/form-data; boundary=" + boundary,
            part + options.metadata_field + "\"\r\nContent-Type: application/json\r\n\r\n" +
                settings.metadata + "\r\n" + part + options.file_field + "\"; filename=\"" +
                std::string(filename) + "\"\r\nContent-Type: application/zip\r\n\r\n",
            "\r\n--" + boundary + "--\r\n"};
}

std::string base64_chunk(std::span<const unsigned char> bytes)
{
    constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string result;
    result.reserve(((bytes.size() + 2) / 3) * 4);
    for (size_t i = 0; i < bytes.size(); i += 3)
    {
        const bool second = i + 1 < bytes.size();
        const bool third = i + 2 < bytes.size();
        const unsigned data = (static_cast<unsigned>(bytes[i]) << 16) |
                              (second ? static_cast<unsigned>(bytes[i + 1]) << 8 : 0U) |
                              (third ? bytes[i + 2] : 0U);
        result += alphabet[(data >> 18) & 63];
        result += alphabet[(data >> 12) & 63];
        result += second ? alphabet[(data >> 6) & 63] : '=';
        result += third ? alphabet[data & 63] : '=';
    }

    return result;
}

struct ParsedEndpoint
{
    std::wstring host;
    std::wstring path;
    INTERNET_PORT port;
    bool secure;
};

Result<ParsedEndpoint> parse_url(std::string_view endpoint)
{
    const auto url = ascii_wide(endpoint);
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = static_cast<DWORD>(-1);
    parts.dwUrlPathLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &parts) || !parts.lpszHostName ||
        !parts.lpszUrlPath)
    {
        return Result<ParsedEndpoint>::failure(
            {ErrorCode::InvalidInput, "Invalid HTTP publication endpoint"});
    }

    return Result<ParsedEndpoint>::success(ParsedEndpoint{{parts.lpszHostName, parts.dwHostNameLength},
                                                          {parts.lpszUrlPath, parts.dwUrlPathLength},
                                                          parts.nPort,
                                                          parts.nScheme == INTERNET_SCHEME_HTTPS});
}

Result<void> configure_timeouts(const HttpHandle &session)
{
    if (!WinHttpSetTimeouts(session.get(), http_call_timeout_ms, http_call_timeout_ms, http_call_timeout_ms,
                            http_call_timeout_ms))
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Cannot configure HTTP publication timeouts"});
    }

    return Result<void>::success();
}

Result<void> configure_safeguards(const HttpHandle &request)
{
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION |
                     WINHTTP_DISABLE_KEEP_ALIVE;
    if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)))
    {
        return Result<void>::failure({ErrorCode::IoFailure, "Cannot configure HTTP publication safeguards"});
    }

    return Result<void>::success();
}

Result<void> add_transfer_headers(const HttpHandle &request, const HttpPublication &settings,
                                  const std::optional<ContentQualification> &content_policy,
                                  const HttpWireBody &body, std::string_view key, std::uint64_t length)
{
    auto sized = add_header(request, L"Content-Length: " + std::to_wstring(length));
    if (auto *error = sized.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    auto typed = add_header(request, L"Content-Type: " + ascii_wide(body.type));
    if (auto *error = typed.error_if())
    {
        return Result<void>::failure(std::move(*error));
    }

    if (!body.disposition.empty())
    {
        auto disposition = add_header(request, ascii_wide(body.disposition));
        if (auto *error = disposition.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    for (const auto &[name, value] : settings.options.headers)
    {
        auto header = add_header(request, ascii_wide(name + ": " + value));
        if (auto *error = header.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    if (content_policy)
    {
        auto policy = add_header(
            request, ascii_wide(std::string(report_digest_header) + ": " + content_policy->report_sha256));
        if (auto *error = policy.error_if())
        {
            return Result<void>::failure(std::move(*error));
        }
    }

    if (settings.idempotency)
    {
        return add_header(request, L"Idempotency-Key: " + ascii_wide(key));
    }

    return Result<void>::success();
}

Result<void> add_bearer(const HttpHandle &request, std::wstring_view token)
{
    if (!token.empty())
    {
        constexpr std::wstring_view prefix = L"Authorization: Bearer ";
        constexpr std::wstring_view alphabet =
            L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~+/=";
        std::array<wchar_t, 1100> header{};
        if (token.size() >= header.size() - prefix.size() ||
            token.find_first_not_of(alphabet) != std::wstring_view::npos)
        {
            return Result<void>::failure({ErrorCode::IoFailure, "Invalid HTTP bearer credential"});
        }

        std::copy(prefix.begin(), prefix.end(), header.begin());
        std::copy(token.begin(), token.end(), header.begin() + prefix.size());
        const bool added = WinHttpAddRequestHeaders(request.get(), header.data(),
                                                    static_cast<DWORD>(prefix.size() + token.size()),
                                                    WINHTTP_ADDREQ_FLAG_ADD);
        SecureZeroMemory(header.data(), sizeof(header));
        if (!added)
        {
            return Result<void>::failure({ErrorCode::IoFailure, "Cannot set HTTP authorization"});
        }
    }

    return Result<void>::success();
}

Result<bool> send_archive_bytes(const File &source, const FileEvidence &evidence, bool base64,
                                std::span<unsigned char> buffer, FileHash &hash,
                                const std::function<Result<void>()> &check,
                                const std::function<Result<bool>(std::string_view)> &write)
{
    auto remaining = evidence.bytes;
    while (remaining)
    {
        auto ready = check();
        if (auto *error = ready.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        const auto expected = static_cast<DWORD>(std::min<std::uint64_t>(remaining, buffer.size()));
        DWORD read = 0;
        if (!ReadFile(source.get(), buffer.data(), expected, &read, nullptr) || read != expected)
        {
            return Result<bool>::failure({ErrorCode::IoFailure, "Verified HTTP archive became unreadable"});
        }

        const auto bytes = buffer.first(read);
        auto hashed = hash.add(bytes);
        if (auto *error = hashed.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        auto sent = base64 ? write(base64_chunk(bytes))
                           : write({reinterpret_cast<const char *>(bytes.data()), bytes.size()});
        if (!sent || !*sent.value_if())
        {
            return sent;
        }

        remaining -= read;
    }

    auto digest = hash.finish();
    if (auto *error = digest.error_if())
    {
        return Result<bool>::failure(std::move(*error));
    }

    if (*digest.value_if() != evidence.sha256)
    {
        return Result<bool>::failure(
            {ErrorCode::DependencyFailure, "HTTP upload source changed; remote outcome is unconfirmed"});
    }

    return Result<bool>::success(true);
}

HttpOutcome confirm_response(const HttpHandle &request, const HttpOptions &options,
                             const FileEvidence &evidence)
{
    DWORD status = 0;
    DWORD status_size = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX))
    {
        return HttpOutcome::InvalidConfirmation;
    }

    switch (status)
    {
    case 408:
    case 429:
    case 500:
    case 502:
    case 503:
    case 504:
        return HttpOutcome::Transient;
    default:
        break;
    }

    if (status < 200 || status >= 300 || status == 202 || status == 206)
    {
        return HttpOutcome::Rejected;
    }

    return confirmed_header(request, options.digest_header, evidence.sha256) &&
                   confirmed_header(request, options.size_header, std::to_string(evidence.bytes))
               ? HttpOutcome::Confirmed
               : HttpOutcome::InvalidConfirmation;
}

namespace
{
Result<HttpOutcome> confirm_request(const HttpHandle &request, const HttpOptions &options,
                                    const FileEvidence &evidence, std::string_view suffix_text,
                                    const std::function<Result<bool>(std::string_view)> &write,
                                    const std::function<Result<void>()> &check)
{
    auto suffix = write(suffix_text);
    if (auto *error = suffix.error_if())
    {
        return Result<HttpOutcome>::failure(std::move(*error));
    }

    if (!*suffix.value_if() || !WinHttpReceiveResponse(request.get(), nullptr))
    {
        return Result<HttpOutcome>::success(transport_error());
    }

    auto finished = check();
    if (auto *error = finished.error_if())
    {
        return Result<HttpOutcome>::failure(std::move(*error));
    }

    return Result<HttpOutcome>::success(confirm_response(request, options, evidence));
}

Result<HttpOutcome> transfer_request(const HttpHandle &request, const HttpOptions &options,
                                     const File &source, const FileEvidence &evidence,
                                     const HttpWireBody &body, std::uint64_t length,
                                     const std::function<Result<void>()> &checkpoint,
                                     const std::function<Result<void>()> &mark_pending)
{
    const auto deadline = platform::MonotonicClock::now() + http_attempt_timeout;
    const auto check = [&]() -> Result<void> {
        if (checkpoint)
        {
            auto ready = checkpoint();
            if (auto *error = ready.error_if())
            {
                return Result<void>::failure(std::move(*error));
            }
        }

        if (platform::MonotonicClock::now() >= deadline)
        {
            return Result<void>::failure(
                {ErrorCode::Unavailable, "HTTP publication timed out; remote outcome is unconfirmed"});
        }

        return Result<void>::success();
    };

    const auto write = [&](std::string_view data) -> Result<bool> {
        auto ready = check();
        if (auto *error = ready.error_if())
        {
            return Result<bool>::failure(std::move(*error));
        }

        if (data.empty())
        {
            return Result<bool>::success(true);
        }

        DWORD count = 0;
        return Result<bool>::success(
            WinHttpWriteData(request.get(), data.data(), static_cast<DWORD>(data.size()), &count) &&
            count == data.size());
    };

    LARGE_INTEGER start{};
    if (!SetFilePointerEx(source.get(), start, nullptr, FILE_BEGIN))
    {
        return Result<HttpOutcome>::failure({ErrorCode::IoFailure, "Cannot rewind verified HTTP archive"});
    }

    auto buffer = std::vector<unsigned char>(http_buffer_size);
    auto hash = open_file_hash();
    if (auto *error = hash.error_if())
    {
        return Result<HttpOutcome>::failure(std::move(*error));
    }

    if (auto ready = check(); !ready)
    {
        return Result<HttpOutcome>::failure(std::move(*ready.error_if()));
    }

    if (auto pending = mark_pending(); !pending)
    {
        return Result<HttpOutcome>::failure(std::move(*pending.error_if()));
    }

    const auto total = length >= std::numeric_limits<DWORD>::max() ? WINHTTP_IGNORE_REQUEST_TOTAL_LENGTH
                                                                   : static_cast<DWORD>(length);
    if (!WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0,
                            total, 0))
    {
        return Result<HttpOutcome>::success(transport_error());
    }

    auto prefix = write(body.prefix);
    if (auto *error = prefix.error_if())
    {
        return Result<HttpOutcome>::failure(std::move(*error));
    }

    if (!*prefix.value_if())
    {
        return Result<HttpOutcome>::success(transport_error());
    }

    auto upload = send_archive_bytes(source, evidence, body.base64, buffer, **hash.value_if(), check, write);
    if (auto *error = upload.error_if())
    {
        return Result<HttpOutcome>::failure(std::move(*error));
    }

    if (!*upload.value_if())
    {
        return Result<HttpOutcome>::success(transport_error());
    }

    return confirm_request(request, options, evidence, body.suffix, write, check);
}
} // namespace

Result<HttpOutcome> send_http(const HttpPublication &settings, const File &source,
                              const FileEvidence &evidence,
                              const std::optional<ContentQualification> &content_policy,
                              const HttpWireBody &body, const std::string &key, std::wstring_view token,
                              const std::function<Result<void>()> &checkpoint,
                              const std::function<Result<void>()> &mark_pending)
{
    const auto &options = settings.options;
    auto parsed = parse_url(options.endpoint);
    if (auto *error = parsed.error_if())
    {
        return Result<HttpOutcome>::failure(std::move(*error));
    }

    const auto &endpoint = *parsed.value_if();
    const auto unavailable = [] {
        return Result<HttpOutcome>::failure(
            {ErrorCode::DependencyFailure, "Cannot initialize HTTP publication"});
    };
    const HttpHandle session(WinHttpOpen(L"DarkHephy", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME,
                                         WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session.get())
    {
        return unavailable();
    }

    auto timeout = configure_timeouts(session);
    if (auto *error = timeout.error_if())
    {
        return Result<HttpOutcome>::failure(std::move(*error));
    }

    const HttpHandle connection(WinHttpConnect(session.get(), endpoint.host.c_str(), endpoint.port, 0));
    if (!connection.get())
    {
        return unavailable();
    }

    const HttpHandle request(
        WinHttpOpenRequest(connection.get(), options.method == HttpMethod::Post ? L"POST" : L"PUT",
                           endpoint.path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                           endpoint.secure ? WINHTTP_FLAG_SECURE : 0));
    if (!request.get())
    {
        return unavailable();
    }

    auto safeguards = configure_safeguards(request);
    if (auto *error = safeguards.error_if())
    {
        return Result<HttpOutcome>::failure(std::move(*error));
    }

    const auto length = body.size(evidence.bytes);
    auto headers = add_transfer_headers(request, settings, content_policy, body, key, length);
    if (auto *error = headers.error_if())
    {
        return Result<HttpOutcome>::failure(std::move(*error));
    }

    auto credential = add_bearer(request, token);
    if (auto *error = credential.error_if())
    {
        return Result<HttpOutcome>::failure(std::move(*error));
    }

    return transfer_request(request, options, source, evidence, body, length, checkpoint, mark_pending);
}
} // namespace dh::artifacts::http_detail
