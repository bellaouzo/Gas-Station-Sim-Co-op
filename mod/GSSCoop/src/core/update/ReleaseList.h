#pragma once
// Reading GitHub's releases list (GET /repos/{owner}/{repo}/releases) for a newer GSSCoop, and the only places
// the updater may connect to.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace gsscoop::core
{

// /releases/latest skips pre-releases, and every GSSCoop release so far is one, so the list is read instead.
inline constexpr const char* k_releases_url =
    "https://api.github.com/repos/bellaouzo/Gas-Station-Sim-Co-op/releases?per_page=20";
inline constexpr const char* k_releases_page = "https://github.com/bellaouzo/Gas-Station-Sim-Co-op/releases";
inline constexpr const char* k_update_user_agent = "GSSCoop-updater";
inline constexpr std::uint64_t k_max_release_zip = 256ull * 1024 * 1024;

struct ReleaseOffer
{
    std::string version;    // "0.6.0-beta"
    std::string page;       // the release's web page
    std::string asset_name; // GSSCoop-0.6.0-beta.zip
    std::string asset_url;  // the asset's API address; asked for as application/octet-stream it redirects to the file
    std::uint64_t size{};
    std::string sha256;  // lowercase hex, from the asset's digest
    std::string problem; // why it can't be installed from the game; empty when it can
};

struct ReleaseCheck
{
    std::string error;                 // the list could not be read
    std::optional<ReleaseOffer> offer; // the newest release later than the running version
};

// Drafts and tags that aren't versions are skipped; pre-releases count. The asset is GSSCoop-<version>.zip,
// or else the only GSSCoop*.zip. Without a size and a sha256 digest the offer is made with a problem set,
// so the player still hears about it.
ReleaseCheck newest_release(std::string_view releases_json, std::string_view current_version);

// "sha256:<64 hex digits>" as lowercase hex; empty for anything else.
std::string sha256_from_digest(std::string_view digest);

struct HttpsUrl
{
    std::string host; // lowercase
    std::string path; // with the query, starting with /
};

// Only https:// on the default port, with no user name or password in it.
std::optional<HttpsUrl> parse_https_url(std::string_view url);

// api.github.com and the hosts GitHub sends release downloads to.
bool update_host_allowed(std::string_view host);

// A redirect's Location against the address that sent it. nullopt unless the result is an allowed https URL.
std::optional<HttpsUrl> follow_redirect(const HttpsUrl& from, std::string_view location);

} // namespace gsscoop::core
