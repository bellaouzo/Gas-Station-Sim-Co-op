#include "Https.h"

#include "core/update/ReleaseList.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
// clang-format off
#include <Windows.h>
#include <winhttp.h>
// clang-format on

#include <format>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::platform
{
namespace
{

constexpr int k_max_redirects = 4;
constexpr int k_resolve_ms = 15000;
constexpr int k_connect_ms = 15000;
constexpr int k_send_ms = 15000;
constexpr int k_receive_ms = 30000;

struct HandleCloser
{
    void operator()(void* h) const { WinHttpCloseHandle(h); }
};
using Handle = std::unique_ptr<void, HandleCloser>;

std::wstring widen_ascii(std::string_view s)
{
    return std::wstring(s.begin(), s.end());
}

std::string error_text(std::string_view what)
{
    return std::format("{} failed (Windows error {})", what, GetLastError());
}

Handle open_session()
{
    const std::wstring agent = widen_ascii(core::k_update_user_agent);
    HINTERNET session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session)
    {
        session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                              WINHTTP_NO_PROXY_BYPASS, 0);
    }
    if (!session)
    {
        return Handle{};
    }
    WinHttpSetTimeouts(session, k_resolve_ms, k_connect_ms, k_send_ms, k_receive_ms);
    DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
    if (!WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols)))
    {
        protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2; // Windows before 11 may not know TLS 1.3
        WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
    }
    return Handle(session);
}

// Redirects are followed by hand so each address is checked before anything is sent to it.
Handle open_request(HINTERNET connect, const core::HttpsUrl& url, std::string_view accept)
{
    const std::wstring path = widen_ascii(url.path);
    Handle request(WinHttpOpenRequest(connect, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                      WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!request)
    {
        return request;
    }
    DWORD features = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &features, sizeof(features));
    DWORD logon = WINHTTP_AUTOLOGON_SECURITY_LEVEL_HIGH;
    WinHttpSetOption(request.get(), WINHTTP_OPTION_AUTOLOGON_POLICY, &logon, sizeof(logon));
    std::wstring headers;
    if (url.host == "api.github.com")
    {
        headers = L"Accept: " + widen_ascii(accept) + L"\r\nX-GitHub-Api-Version: 2022-11-28\r\n";
    }
    if (!headers.empty())
    {
        WinHttpAddRequestHeaders(request.get(), headers.c_str(), static_cast<DWORD>(-1L), WINHTTP_ADDREQ_FLAG_ADD);
    }
    return request;
}

std::optional<std::string> location_of(HINTERNET request)
{
    DWORD size = 0;
    WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, nullptr, &size,
                        WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || size == 0 || size > 64 * 1024)
    {
        return std::nullopt;
    }
    std::wstring text(size / sizeof(wchar_t), L'\0');
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, text.data(), &size,
                             WINHTTP_NO_HEADER_INDEX))
    {
        return std::nullopt;
    }
    text.resize(size / sizeof(wchar_t));
    std::string out;
    for (const wchar_t c : text)
    {
        if (c > 0x7E)
        {
            return std::nullopt;
        }
        out += static_cast<char>(c);
    }
    return out;
}

HttpsResult read_body(HINTERNET request, const std::function<bool(std::span<const std::uint8_t>)>& body,
                      const std::atomic<bool>* cancel)
{
    std::vector<std::uint8_t> buffer(1 << 16);
    while (true)
    {
        if (cancel && cancel->load())
        {
            return {false, 200, "cancelled"};
        }
        DWORD got = 0;
        if (!WinHttpReadData(request, buffer.data(), static_cast<DWORD>(buffer.size()), &got))
        {
            return {false, 200, error_text("reading the download")};
        }
        if (got == 0)
        {
            return {true, 200, {}};
        }
        if (!body(std::span(buffer.data(), got)))
        {
            return {false, 200, "the download was not what GitHub said it would be"};
        }
    }
}

} // namespace

HttpsResult https_get(std::string_view url_text, std::string_view accept,
                      const std::function<bool(std::span<const std::uint8_t>)>& body, const std::atomic<bool>* cancel)
{
    auto url = core::parse_https_url(url_text);
    if (!url || !core::update_host_allowed(url->host))
    {
        return {false, 0, "refusing an address that is not GitHub over HTTPS"};
    }
    Handle session = open_session();
    if (!session)
    {
        return {false, 0, error_text("starting WinHTTP")};
    }
    for (int hop = 0; hop <= k_max_redirects; ++hop)
    {
        const std::wstring host = widen_ascii(url->host);
        Handle connect(WinHttpConnect(session.get(), host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0));
        Handle request = connect ? open_request(connect.get(), *url, accept) : Handle{};
        if (!request)
        {
            return {false, 0, error_text("opening the connection")};
        }
        if (!WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.get(), nullptr))
        {
            return {false, 0, error_text("connecting to " + url->host)};
        }
        DWORD status = 0;
        DWORD size = sizeof(status);
        if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX))
        {
            return {false, 0, error_text("reading the answer")};
        }
        const int code = static_cast<int>(status);
        if (code == 200)
        {
            return read_body(request.get(), body, cancel);
        }
        if (code != 301 && code != 302 && code != 303 && code != 307 && code != 308)
        {
            return {false, code, std::format("{} answered HTTP {}", url->host, code)};
        }
        const auto location = location_of(request.get());
        auto next = location ? core::follow_redirect(*url, *location) : std::nullopt;
        if (!next)
        {
            return {false, code, "refusing a redirect away from GitHub"};
        }
        url = std::move(next);
    }
    return {false, 0, "too many redirects"};
}

} // namespace gsscoop::platform
