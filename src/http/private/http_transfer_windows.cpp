#include "http_transfer_windows.hpp"
#include "darkhephy/artifacts/contracts/file_readback.hpp"
#include "darkhephy/models/json.hpp"
#include "darkhephy/platform_contracts/windows_files.hpp"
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
        if (!handle)
        {
            throw std::runtime_error("Cannot initialize HTTP publication");
        }
    }

    ~HttpHandle()
    {
        WinHttpCloseHandle(handle);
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

void add_header(const HttpHandle &request, const std::wstring &line)
{
    if (!WinHttpAddRequestHeaders(request.get(), line.c_str(), static_cast<DWORD>(line.size()),
                                  WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE))
    {
        throw std::runtime_error("Cannot set HTTP publication headers");
    }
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

ParsedEndpoint parse_url(std::string_view endpoint)
{
    const auto url = ascii_wide(endpoint);
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = static_cast<DWORD>(-1);
    parts.dwUrlPathLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &parts) || !parts.lpszHostName ||
        !parts.lpszUrlPath)
    {
        throw std::invalid_argument("Invalid HTTP publication endpoint");
    }

    return {{parts.lpszHostName, parts.dwHostNameLength},
            {parts.lpszUrlPath, parts.dwUrlPathLength},
            parts.nPort,
            parts.nScheme == INTERNET_SCHEME_HTTPS};
}

void configure_timeouts(const HttpHandle &session)
{
    if (!WinHttpSetTimeouts(session.get(), http_call_timeout_ms, http_call_timeout_ms, http_call_timeout_ms,
                            http_call_timeout_ms))
    {
        throw std::runtime_error("Cannot configure HTTP publication timeouts");
    }
}

void configure_safeguards(const HttpHandle &request)
{
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION |
                     WINHTTP_DISABLE_KEEP_ALIVE;
    if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)))
    {
        throw std::runtime_error("Cannot configure HTTP publication safeguards");
    }
}

void add_transfer_headers(const HttpHandle &request, const HttpPublication &settings,
                          const std::optional<ContentQualification> &content_policy, const HttpWireBody &body,
                          std::string_view key, std::uint64_t length)
{
    add_header(request, L"Content-Length: " + std::to_wstring(length));
    add_header(request, L"Content-Type: " + ascii_wide(body.type));
    if (!body.disposition.empty())
    {
        add_header(request, ascii_wide(body.disposition));
    }

    for (const auto &[name, value] : settings.options.headers)
    {
        add_header(request, ascii_wide(name + ": " + value));
    }

    if (content_policy)
    {
        add_header(request,
                   ascii_wide(std::string(report_digest_header) + ": " + content_policy->report_sha256));
    }

    if (settings.idempotency)
    {
        add_header(request, L"Idempotency-Key: " + ascii_wide(key));
    }
}

void add_bearer(const HttpHandle &request, std::wstring_view token)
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
            throw std::runtime_error("Invalid HTTP bearer credential");
        }

        std::copy(prefix.begin(), prefix.end(), header.begin());
        std::copy(token.begin(), token.end(), header.begin() + prefix.size());
        const bool added = WinHttpAddRequestHeaders(request.get(), header.data(),
                                                    static_cast<DWORD>(prefix.size() + token.size()),
                                                    WINHTTP_ADDREQ_FLAG_ADD);
        SecureZeroMemory(header.data(), sizeof(header));
        if (!added)
        {
            throw std::runtime_error("Cannot set HTTP authorization");
        }
    }
}

bool send_archive_bytes(const File &source, const FileEvidence &evidence, bool base64,
                        std::span<unsigned char> buffer, FileHash &hash, const std::function<void()> &check,
                        const std::function<bool(std::string_view)> &write)
{
    auto remaining = evidence.bytes;
    while (remaining)
    {
        check();
        const auto expected = static_cast<DWORD>(std::min<std::uint64_t>(remaining, buffer.size()));
        DWORD read = 0;
        if (!ReadFile(source.get(), buffer.data(), expected, &read, nullptr) || read != expected)
        {
            throw std::runtime_error("Verified HTTP archive became unreadable");
        }

        const auto bytes = buffer.first(read);
        hash.add(bytes);
        if (base64 ? !write(base64_chunk(bytes))
                   : !write({reinterpret_cast<const char *>(bytes.data()), bytes.size()}))
        {
            return false;
        }

        remaining -= read;
    }

    if (hash.finish() != evidence.sha256)
    {
        throw std::runtime_error("HTTP upload source changed; remote outcome is unconfirmed");
    }

    return true;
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

HttpOutcome send_http(const HttpPublication &settings, const File &source, const FileEvidence &evidence,
                      const std::optional<ContentQualification> &content_policy, const HttpWireBody &body,
                      const std::string &key, std::wstring_view token,
                      const std::function<void()> &checkpoint, const std::function<void()> &mark_pending)
{
    const auto &options = settings.options;
    const auto endpoint = parse_url(options.endpoint);
    const HttpHandle session(WinHttpOpen(L"DarkHephy", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME,
                                         WINHTTP_NO_PROXY_BYPASS, 0));
    configure_timeouts(session);
    const HttpHandle connection(WinHttpConnect(session.get(), endpoint.host.c_str(), endpoint.port, 0));
    const HttpHandle request(
        WinHttpOpenRequest(connection.get(), options.method == HttpMethod::Post ? L"POST" : L"PUT",
                           endpoint.path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                           endpoint.secure ? WINHTTP_FLAG_SECURE : 0));
    configure_safeguards(request);
    const auto length = body.size(evidence.bytes);
    add_transfer_headers(request, settings, content_policy, body, key, length);
    add_bearer(request, token);

    const auto deadline = platform::MonotonicClock::now() + http_attempt_timeout;
    const auto check = [&] {
        if (checkpoint)
        {
            checkpoint();
        }

        if (platform::MonotonicClock::now() >= deadline)
        {
            throw std::runtime_error("HTTP publication timed out; remote outcome is unconfirmed");
        }
    };

    const auto write = [&](std::string_view data) {
        check();
        if (data.empty())
        {
            return true;
        }

        DWORD count = 0;
        return WinHttpWriteData(request.get(), data.data(), static_cast<DWORD>(data.size()), &count) &&
               count == data.size();
    };
    LARGE_INTEGER start{};
    if (!SetFilePointerEx(source.get(), start, nullptr, FILE_BEGIN))
    {
        throw std::runtime_error("Cannot rewind verified HTTP archive");
    }

    auto buffer = std::vector<unsigned char>(http_buffer_size);
    auto hash = open_file_hash();
    check();
    mark_pending();
    const auto total = length >= std::numeric_limits<DWORD>::max() ? WINHTTP_IGNORE_REQUEST_TOTAL_LENGTH
                                                                   : static_cast<DWORD>(length);
    if (!WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0,
                            total, 0) ||
        !write(body.prefix))
    {
        return transport_error();
    }

    if (!send_archive_bytes(source, evidence, body.base64, buffer, *hash, check, write))
    {
        return transport_error();
    }

    if (!write(body.suffix) || !WinHttpReceiveResponse(request.get(), nullptr))
    {
        return transport_error();
    }

    check();
    return confirm_response(request, options, evidence);
}
} // namespace dh::artifacts::http_detail
