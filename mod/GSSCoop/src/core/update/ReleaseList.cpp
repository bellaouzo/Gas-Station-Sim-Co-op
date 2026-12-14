#include "ReleaseList.h"

#include "Json.h"
#include "SemVer.h"

#include <algorithm>
#include <cctype>

namespace gsscoop::core
{
namespace
{

std::string lower(std::string_view s)
{
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

bool starts_with_nocase(std::string_view s, std::string_view prefix)
{
    return s.size() >= prefix.size() && lower(s.substr(0, prefix.size())) == prefix;
}

bool ends_with_nocase(std::string_view s, std::string_view suffix)
{
    return s.size() >= suffix.size() && lower(s.substr(s.size() - suffix.size())) == suffix;
}

const JsonValue* pick_asset(const JsonValue& release, const std::string& version)
{
    const JsonValue* assets = release.find("assets");
    if (!assets || assets->kind != JsonValue::Kind::Array)
    {
        return nullptr;
    }
    const std::string exact = lower("GSSCoop-" + version + ".zip");
    const JsonValue* only = nullptr;
    int zips = 0;
    for (const auto& asset : assets->items)
    {
        const std::string name = asset.string_at("name");
        if (lower(name) == exact)
        {
            return &asset;
        }
        if (starts_with_nocase(name, "gsscoop") && ends_with_nocase(name, ".zip"))
        {
            only = &asset;
            ++zips;
        }
    }
    return zips == 1 ? only : nullptr;
}

ReleaseOffer make_offer(const JsonValue& release, std::string version)
{
    ReleaseOffer offer;
    offer.version = std::move(version);
    offer.page = release.string_at("html_url");
    if (!offer.page.starts_with("https://github.com/"))
    {
        offer.page = k_releases_page;
    }
    const JsonValue* asset = pick_asset(release, offer.version);
    if (!asset)
    {
        offer.problem = "the release has no GSSCoop zip to download";
        return offer;
    }
    offer.asset_name = asset->string_at("name");
    offer.asset_url = asset->string_at("url");
    offer.size = asset->count_at("size").value_or(0);
    offer.sha256 = sha256_from_digest(asset->string_at("digest"));
    const auto url = parse_https_url(offer.asset_url);
    if (!url || url->host != "api.github.com")
    {
        offer.problem = "the release's download address is not on api.github.com";
    }
    else if (offer.size == 0 || offer.size > k_max_release_zip)
    {
        offer.problem = "the release's zip has no usable size";
    }
    else if (offer.sha256.empty())
    {
        offer.problem = "GitHub gives no SHA-256 for the release's zip, so it can't be checked";
    }
    return offer;
}

bool is_hex(std::string_view s)
{
    return std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isxdigit(c) != 0; });
}

} // namespace

ReleaseCheck newest_release(std::string_view releases_json, std::string_view current_version)
{
    const auto doc = parse_json(releases_json);
    if (!doc || doc->kind != JsonValue::Kind::Array)
    {
        return {"GitHub's answer was not a list of releases", std::nullopt};
    }
    const JsonValue* best = nullptr;
    std::optional<SemVer> best_version;
    std::string best_text;
    for (const auto& release : doc->items)
    {
        if (release.kind != JsonValue::Kind::Object || release.bool_at("draft"))
        {
            continue;
        }
        const std::string text = tag_version(release.string_at("tag_name"));
        const auto version = parse_semver(text);
        if (!version || (best_version && compare_semver(*version, *best_version) <= 0))
        {
            continue;
        }
        best = &release;
        best_version = version;
        best_text = text;
    }
    if (!best || !is_newer_version(best_text, current_version))
    {
        return {};
    }
    return {{}, make_offer(*best, best_text)};
}

std::string sha256_from_digest(std::string_view digest)
{
    constexpr std::string_view k_prefix = "sha256:";
    if (!starts_with_nocase(digest, k_prefix))
    {
        return {};
    }
    const std::string_view hex = digest.substr(k_prefix.size());
    return hex.size() == 64 && is_hex(hex) ? lower(hex) : std::string{};
}

std::optional<HttpsUrl> parse_https_url(std::string_view url)
{
    constexpr std::string_view k_scheme = "https://";
    if (!starts_with_nocase(url, k_scheme))
    {
        return std::nullopt;
    }
    url.remove_prefix(k_scheme.size());
    const std::size_t end = url.find_first_of("/?#");
    const std::string_view authority = url.substr(0, end);
    if (authority.empty() || authority.find_first_of("@:\\ ") != std::string_view::npos)
    {
        return std::nullopt;
    }
    for (const char c : authority)
    {
        const auto u = static_cast<unsigned char>(c);
        if (!std::isalnum(u) && c != '.' && c != '-')
        {
            return std::nullopt;
        }
    }
    std::string path = end == std::string_view::npos ? std::string("/") : std::string(url.substr(end));
    if (const std::size_t hash = path.find('#'); hash != std::string::npos)
    {
        path.erase(hash);
    }
    if (path.empty() || path[0] != '/')
    {
        path.insert(path.begin(), '/');
    }
    for (const char c : path)
    {
        if (static_cast<unsigned char>(c) <= 0x20 || static_cast<unsigned char>(c) >= 0x7F)
        {
            return std::nullopt;
        }
    }
    return HttpsUrl{lower(authority), std::move(path)};
}

bool update_host_allowed(std::string_view host)
{
    constexpr std::string_view k_hosts[] = {
        "api.github.com",
        "github.com",
        "objects.githubusercontent.com",
        "release-assets.githubusercontent.com",
    };
    const std::string h = lower(host);
    return std::find(std::begin(k_hosts), std::end(k_hosts), h) != std::end(k_hosts);
}

std::optional<HttpsUrl> follow_redirect(const HttpsUrl& from, std::string_view location)
{
    std::optional<HttpsUrl> next;
    if (location.starts_with("/") && !location.starts_with("//"))
    {
        next = parse_https_url("https://" + from.host + std::string(location));
    }
    else
    {
        next = parse_https_url(location);
    }
    if (!next || !update_host_allowed(next->host))
    {
        return std::nullopt;
    }
    return next;
}

} // namespace gsscoop::core
