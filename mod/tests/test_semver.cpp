#include "Check.h"
#include "core/update/SemVer.h"
#include "core/update/VersionAdvice.h"

#include <string>
#include <vector>

using namespace gsscoop::core;

TEST(semver_parses_release_tags)
{
    const auto v = parse_semver("v0.5.0-beta");
    CHECK(v.has_value());
    if (v)
    {
        CHECK_EQ(v->major, 0u);
        CHECK_EQ(v->minor, 5u);
        CHECK_EQ(v->patch, 0u);
        CHECK_EQ(v->pre, std::vector<std::string>{"beta"});
    }
    const auto build = parse_semver("1.2.3-rc.1+exp.sha.5114f85");
    CHECK(build && build->pre == (std::vector<std::string>{"rc", "1"}));
    CHECK(parse_semver("10.20.30").has_value());
    for (const char* bad : {"", "1", "1.2", "1.2.3.4", "01.2.3", "1.2.3-", "1.2.3-beta..1", "1.2.3-01", "1.2.x",
                            "1.2.3-be ta", "1.2.3+", "-1.2.3", "v", "99999999999.0.0"})
    {
        CHECK(!parse_semver(bad).has_value());
    }
}

TEST(semver_precedence_follows_the_spec)
{
    // https://semver.org/#spec-item-11
    const char* ordered[] = {"1.0.0-alpha", "1.0.0-alpha.1", "1.0.0-alpha.beta",
                             "1.0.0-beta",  "1.0.0-beta.2",  "1.0.0-beta.11",
                             "1.0.0-rc.1",  "1.0.0",         "1.0.1",
                             "1.1.0",       "2.0.0"};
    for (std::size_t i = 0; i + 1 < std::size(ordered); ++i)
    {
        CHECK(is_newer_version(ordered[i + 1], ordered[i]));
        CHECK(!is_newer_version(ordered[i], ordered[i + 1]));
    }
    CHECK(is_newer_version("0.5.0-beta", "0.5.0-alpha"));
    CHECK(is_newer_version("0.5.0", "0.5.0-beta"));
    CHECK(is_newer_version("0.6.0-alpha", "0.5.0"));
    CHECK(is_newer_version("0.10.0", "0.9.0"));
    CHECK(!is_newer_version("0.5.0-beta", "0.5.0-beta"));
    CHECK(!is_newer_version("0.5.0-beta+other", "0.5.0-beta")); // build metadata never counts
    CHECK(!is_newer_version("0.6.0", "not a version"));
    CHECK(!is_newer_version("garbage", "0.1.0"));
}

TEST(semver_tag_version)
{
    CHECK_EQ(tag_version("v0.5.0-beta"), std::string("0.5.0-beta"));
    CHECK_EQ(tag_version("0.4.0-alpha"), std::string("0.4.0-alpha"));
    CHECK_EQ(tag_version("release-1"), std::string());
    CHECK_EQ(tag_version(""), std::string());
}

TEST(version_advice_says_who_is_older)
{
    const std::string older = protocol_refusal(46, 47, "0.6.0-beta");
    CHECK(older.find("your GSSCoop is older") != std::string::npos);
    CHECK(older.find("0.6.0-beta") != std::string::npos);
    CHECK(older.find("Update button") != std::string::npos);
    const std::string newer = protocol_refusal(48, 47, "0.5.0-beta");
    CHECK(newer.find("host's GSSCoop is older") != std::string::npos);
    CHECK(newer.find("the host needs to update") != std::string::npos);
    CHECK(newer.find("47") != std::string::npos && newer.find("48") != std::string::npos);

    CHECK(mod_version_refusal("0.5.0-beta", "0.6.0").find("your GSSCoop 0.5.0-beta is older") != std::string::npos);
    CHECK(mod_version_refusal("0.6.0", "0.5.0-beta").find("the host needs to update") != std::string::npos);
    CHECK(mod_version_refusal("dev", "0.5.0").find("install the same version") != std::string::npos);

    CHECK(refused_joiner_note(true).find("newer") != std::string::npos);
    CHECK(refused_joiner_note(false).find("older") != std::string::npos);
    CHECK(refused_joiner_note(std::nullopt).find("another") != std::string::npos);

    CHECK(lobby_version_text("48", 47, "0.6.0").find("newer GSSCoop") != std::string::npos);
    CHECK(lobby_version_text("46", 47, "").find("the host needs to update") != std::string::npos);
    CHECK(lobby_version_text("x", 47, "").find("protocol x") != std::string::npos);
}
