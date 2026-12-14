#pragma once
// HTTPS GETs for the updater through WinHTTP. Every address, redirects included, must pass
// core::update_host_allowed. Sends only a generic User-Agent and the Accept header asked for: no cookies,
// no Windows sign-in, nothing about the player. Blocking; call it off the game thread.
#include <atomic>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>

namespace gsscoop::platform
{

struct HttpsResult
{
    bool ok{};
    int status{}; // the last HTTP status, 0 if none came
    std::string error;
};

// body gets the response in chunks; returning false from it stops the download with an error.
// cancel, when set, is checked between chunks.
HttpsResult https_get(std::string_view url, std::string_view accept,
                      const std::function<bool(std::span<const std::uint8_t>)>& body,
                      const std::atomic<bool>* cancel = nullptr);

} // namespace gsscoop::platform
