#include "Check.h"
#include "core/update/Json.h"
#include "core/update/ReleaseList.h"
#include "core/update/UpdateStatus.h"

#include <string>

using namespace gsscoop::core;

namespace
{

const std::string k_hash = "b6157acaf1bd726f6dbfa94aa1df1c33491bfdb6837496b7438e9007c2ad3ca2";

// The fields GitHub's releases list has for each release and asset, trimmed to what the updater reads.
std::string release(const std::string& tag, bool prerelease, bool draft, const std::string& assets)
{
    return R"({"tag_name":")" + tag + R"(","prerelease":)" + (prerelease ? "true" : "false") + R"(,"draft":)" +
           (draft ? "true" : "false") +
           R"(,"html_url":"https://github.com/bellaouzo/Gas-Station-Sim-Co-op/releases/tag/)" + tag +
           R"(","body":"Notes with \"quotes\", \u00e9 and \ud83d\ude00","assets":[)" + assets + "]}";
}

std::string asset(const std::string& name, const std::string& digest, const std::string& size = "11347367")
{
    return R"({"url":"https://api.github.com/repos/bellaouzo/Gas-Station-Sim-Co-op/releases/assets/878072713",)"
           R"("name":")" +
           name + R"(","content_type":"application/zip","size":)" + size + R"(,"digest":)" + digest +
           R"(,"browser_download_url":"https://github.com/x/y/releases/download/v/)" + name + R"("})";
}

std::string good_asset(const std::string& version)
{
    return asset("GSSCoop-" + version + ".zip", "\"sha256:" + k_hash + "\"");
}

} // namespace

TEST(json_reads_values)
{
    const auto v = parse_json(R"( {"a": [1, -2.5e3, true, false, null], "s": "x\n\u0041\/", "o": {}} )");
    CHECK(v.has_value());
    if (v)
    {
        const JsonValue* a = v->find("a");
        CHECK(a && a->kind == JsonValue::Kind::Array && a->items.size() == 5);
        if (a && a->items.size() == 5)
        {
            CHECK_EQ(a->items[1].text, std::string("-2.5e3"));
            CHECK(a->items[2].boolean && !a->items[3].boolean);
            CHECK(a->items[4].kind == JsonValue::Kind::Null);
        }
        CHECK_EQ(v->string_at("s"), std::string("x\nA/"));
        CHECK(v->find("o") && v->find("o")->kind == JsonValue::Kind::Object);
        CHECK(!v->find("missing"));
    }
    const auto unicode = parse_json(R"("\u00e9\ud83d\ude00")");
    CHECK(unicode && unicode->text == "\xC3\xA9\xF0\x9F\x98\x80");
    const auto n = parse_json(R"({"size": 11347367, "neg": -1, "frac": 1.5})");
    CHECK(n && n->count_at("size") == std::optional<std::uint64_t>(11347367));
    CHECK(n && !n->count_at("neg") && !n->count_at("frac") && !n->count_at("none"));
}

TEST(json_refuses_bad_text)
{
    for (const char* bad : {"", "{", "[1,]", R"({"a":1,})", R"({"a" 1})", "01", "1.", "-", "tru", R"("\x")",
                            R"("\ud83d")", R"("\ude00")", "[1] 2", "\"a\nb\"", "{\"a\":}", "+1"})
    {
        CHECK(!parse_json(bad).has_value());
    }
    CHECK(!parse_json(std::string(100, '[') + std::string(100, ']')).has_value()); // too deep
    CHECK(parse_json(std::string(10, '[') + std::string(10, ']')).has_value());
}

TEST(release_list_picks_the_newest_newer_release)
{
    const std::string list = "[" + release("v0.7.0-alpha", true, true, good_asset("0.7.0-alpha")) + "," +
                             release("v0.6.0-beta", true, false, good_asset("0.6.0-beta")) + "," +
                             release("v0.5.0-beta", true, false, good_asset("0.5.0-beta")) + "," +
                             release("nightly", false, false, good_asset("x")) + "]";
    const auto found = newest_release(list, "0.5.0-beta");
    CHECK(found.error.empty());
    CHECK(found.offer.has_value());
    if (found.offer)
    {
        CHECK_EQ(found.offer->version, std::string("0.6.0-beta")); // the draft is skipped
        CHECK_EQ(found.offer->asset_name, std::string("GSSCoop-0.6.0-beta.zip"));
        CHECK_EQ(found.offer->size, std::uint64_t{11347367});
        CHECK_EQ(found.offer->sha256, k_hash);
        CHECK(found.offer->problem.empty());
        CHECK(found.offer->asset_url.starts_with("https://api.github.com/"));
        CHECK(found.offer->page.ends_with("/tag/v0.6.0-beta"));
    }
    CHECK(!newest_release(list, "0.6.0-beta").offer.has_value());
    CHECK(!newest_release(list, "0.6.0").offer.has_value());     // a release is newer than its betas
    CHECK(!newest_release(list, "0.9.0-dev").offer.has_value()); // never offers an older release
    CHECK(newest_release("[]", "0.1.0").error.empty());
    CHECK(!newest_release("{\"message\":\"API rate limit exceeded\"}", "0.1.0").error.empty());
    CHECK(!newest_release("<html>", "0.1.0").error.empty());
}

TEST(release_list_needs_a_checkable_asset)
{
    const auto offer_for = [](const std::string& assets) {
        return newest_release("[" + release("v0.6.0", false, false, assets) + "]", "0.5.0").offer;
    };
    const auto no_digest = offer_for(asset("GSSCoop-0.6.0.zip", "null"));
    CHECK(no_digest && no_digest->problem.find("SHA-256") != std::string::npos);
    const auto md5 = offer_for(asset("GSSCoop-0.6.0.zip", "\"md5:abc\""));
    CHECK(md5 && !md5->problem.empty());
    const auto no_size = offer_for(asset("GSSCoop-0.6.0.zip", "\"sha256:" + k_hash + "\"", "0"));
    CHECK(no_size && !no_size->problem.empty());
    const auto none = offer_for("");
    CHECK(none && none->problem.find("no GSSCoop zip") != std::string::npos);
    const auto two = offer_for(good_asset("a") + "," + good_asset("b"));
    CHECK(two && !two->problem.empty());
    const auto one_other = offer_for(asset("GSSCoop.zip", "\"sha256:" + k_hash + "\"") + "," +
                                     asset("source.zip", "\"sha256:" + k_hash + "\""));
    CHECK(one_other && one_other->problem.empty() && one_other->asset_name == "GSSCoop.zip");
}

TEST(release_digest_and_urls)
{
    CHECK_EQ(sha256_from_digest("sha256:" + k_hash), k_hash);
    CHECK_EQ(sha256_from_digest("SHA256:B6157ACAF1BD726F6DBFA94AA1DF1C33491BFDB6837496B7438E9007C2AD3CA2"), k_hash);
    CHECK(sha256_from_digest("sha256:" + k_hash.substr(1)).empty());
    CHECK(sha256_from_digest("sha256:" + k_hash.substr(1) + "g").empty());
    CHECK(sha256_from_digest(k_hash).empty());

    const auto api = parse_https_url(k_releases_url);
    CHECK(api && api->host == "api.github.com" && api->path.starts_with("/repos/") && api->path.ends_with("=20"));
    CHECK(parse_https_url("https://GitHub.com") && parse_https_url("https://GitHub.com")->path == "/");
    for (const char* bad : {"http://api.github.com/x", "https://api.github.com:8443/x", "https://user@api.github.com/",
                            "https:///x", "ftp://github.com/", "https://api.github.com/a b", "https://a_b.com/"})
    {
        CHECK(!parse_https_url(bad).has_value());
    }
    CHECK(update_host_allowed("api.github.com"));
    CHECK(update_host_allowed("release-assets.githubusercontent.com"));
    CHECK(update_host_allowed("objects.githubusercontent.com"));
    CHECK(!update_host_allowed("evil.githubusercontent.com.example.com"));
    CHECK(!update_host_allowed("example.com"));

    const HttpsUrl from{"api.github.com", "/repos/x/releases/assets/1"};
    const auto storage =
        follow_redirect(from, "https://release-assets.githubusercontent.com/github-production/1?sig=a%2Fb");
    CHECK(storage && storage->host == "release-assets.githubusercontent.com" &&
          storage->path.find("sig=") != std::string::npos);
    const auto relative = follow_redirect(from, "/repos/x/releases/assets/2");
    CHECK(relative && relative->host == "api.github.com");
    CHECK(!follow_redirect(from, "https://example.com/file.zip"));
    CHECK(!follow_redirect(from, "http://release-assets.githubusercontent.com/x"));
    CHECK(!follow_redirect(from, "//example.com/x"));
}

TEST(update_status_texts)
{
    UpdateStatus s;
    s.current = "0.5.0-beta";
    CHECK_EQ(version_label(s), std::string("0.5.0-beta (dev build)"));
    s.release_build = true;
    CHECK_EQ(version_label(s), std::string("0.5.0-beta"));
    CHECK(update_menu_text(s).empty());
    CHECK(update_panel_text(s).find("AutoUpdate") != std::string::npos);
    s.phase = UpdateStatus::Phase::UpToDate;
    CHECK(update_menu_text(s).empty() && update_button_text(s).empty());

    s.phase = UpdateStatus::Phase::Available;
    s.latest = "0.6.0-beta";
    CHECK(s.can_install());
    CHECK_EQ(update_button_text(s), std::string("Update GSSCoop to 0.6.0-beta"));
    CHECK(update_menu_text(s).find("0.6.0-beta is out") != std::string::npos);
    CHECK(!update_text_is_warning(s));
    s.problem = "it comes with another UE4SS";
    CHECK(!s.can_install() && update_button_text(s).empty() && update_text_is_warning(s));
    CHECK(update_menu_text(s).find("release page") != std::string::npos);
    s.problem.clear();

    s.phase = UpdateStatus::Phase::Downloading;
    s.progress = 0.426f;
    CHECK(!s.can_install());
    CHECK(update_menu_text(s).find("43%") != std::string::npos);
    s.phase = UpdateStatus::Phase::Failed;
    s.detail = "the download failed";
    CHECK(s.can_install() && update_button_text(s) == "Try the update again" && update_text_is_warning(s));
    s.phase = UpdateStatus::Phase::Installed;
    s.detail = "C:\\backup";
    CHECK(!s.can_install() && update_menu_text(s).find("Restart") != std::string::npos);
    CHECK(update_panel_text(s).find("C:\\backup") != std::string::npos);
}
