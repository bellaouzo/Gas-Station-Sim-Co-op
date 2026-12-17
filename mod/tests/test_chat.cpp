#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/ChatSync.h"

#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using namespace gsscoop::core;

namespace
{

using Players = std::vector<std::pair<PlayerId, std::string>>;

ChatLine line_at(double at, std::string text)
{
    return ChatLine{2, "Joel", std::move(text), at};
}

} // namespace

TEST(chat_clean_keeps_plain_text)
{
    CHECK_EQ(clean_chat_text("hello there"), std::string("hello there"));
    CHECK_EQ(clean_chat_text("caf\xc3\xa9 \xe2\x82\xac 5"), std::string("caf\xc3\xa9 \xe2\x82\xac 5"));
}

TEST(chat_clean_drops_controls_and_squeezes_spaces)
{
    CHECK_EQ(clean_chat_text("  a\tb\r\nc   d  "), std::string("a b c d"));
    CHECK_EQ(clean_chat_text(std::string("a\0b", 3)), std::string("a b"));
    CHECK_EQ(clean_chat_text("x\x7f\xc2\x85y"), std::string("x y"));
    // right-to-left override and isolate marks
    CHECK_EQ(clean_chat_text("ab\xe2\x80\xae"
                             "cd\xe2\x81\xa6"),
             std::string("ab cd"));
    CHECK(clean_chat_text(" \t\n ").empty());
    CHECK(clean_chat_text("").empty());
}

TEST(chat_clean_replaces_broken_utf8)
{
    CHECK_EQ(clean_chat_text("a\xff"
                             "b"),
             std::string("a?b"));
    CHECK_EQ(clean_chat_text("a\xc3"), std::string("a?"));
    CHECK_EQ(clean_chat_text("\xc0\xaf"), std::string("??"));      // overlong '/'
    CHECK_EQ(clean_chat_text("\xed\xa0\x80"), std::string("???")); // a surrogate
    CHECK_EQ(clean_chat_text("\xf0\x9f\x98\x80"), std::string("\xf0\x9f\x98\x80"));
}

TEST(chat_clean_cuts_between_characters)
{
    const std::string ascii = clean_chat_text(std::string(300, 'a'));
    CHECK_EQ(ascii.size(), k_max_chat_bytes);
    std::string wide;
    for (int i = 0; i < 100; ++i)
    {
        wide += "\xe2\x82\xac"; // three bytes each
    }
    const std::string cut = clean_chat_text(wide);
    CHECK_EQ(cut.size(), std::size_t{198});
    CHECK(valid_chat_text(cut));
    CHECK_EQ(clean_chat_text(cut), cut);
}

TEST(chat_rate_limit_allows_a_burst_then_refills)
{
    ChatRateLimit limit;
    for (int i = 0; i < 4; ++i)
    {
        CHECK(limit.allow(2, 10.0));
    }
    CHECK(!limit.allow(2, 10.0));
    CHECK(limit.allow(3, 10.0)); // each player has their own
    CHECK(!limit.allow(2, 11.0));
    CHECK(limit.allow(2, 11.6));
    CHECK(!limit.allow(2, 11.7));
    limit.forget(2);
    CHECK(limit.allow(2, 11.8));
}

TEST(chat_rate_limit_never_saves_more_than_the_burst)
{
    ChatRateLimit limit;
    CHECK(limit.allow(2, 0.0));
    int sent = 0;
    while (limit.allow(2, 1000.0))
    {
        ++sent;
    }
    CHECK_EQ(sent, 4);
}

TEST(chat_log_fades_lines_when_closed)
{
    ChatLog log;
    log.add(line_at(100.0, "one"));
    auto shown = log.visible(100.0, false);
    CHECK_EQ(shown.size(), std::size_t{1});
    CHECK_EQ(shown[0].alpha, 1.f);
    CHECK_EQ(shown[0].name, std::string("Joel"));
    shown = log.visible(100.0 + ChatLog::k_show_seconds - ChatLog::k_fade_seconds / 2, false);
    CHECK(shown.size() == 1 && shown[0].alpha > 0.4f && shown[0].alpha < 0.6f);
    CHECK(log.visible(100.0 + ChatLog::k_show_seconds, false).empty());
}

TEST(chat_log_shows_history_while_open)
{
    ChatLog log;
    for (int i = 0; i < 20; ++i)
    {
        log.add(line_at(i, std::to_string(i)));
    }
    const double later = 1000.0;
    CHECK(log.visible(later, false).empty());
    const auto open = log.visible(later, true);
    CHECK_EQ(open.size(), ChatLog::k_open_lines);
    CHECK_EQ(open.front().text, std::string("8"));
    CHECK_EQ(open.back().text, std::string("19"));
    CHECK_EQ(open.back().alpha, 1.f);
}

TEST(chat_log_closed_shows_the_newest_few)
{
    ChatLog log;
    for (int i = 0; i < 10; ++i)
    {
        log.add(line_at(50.0, std::to_string(i)));
    }
    const auto shown = log.visible(51.0, false);
    CHECK_EQ(shown.size(), ChatLog::k_closed_lines);
    CHECK_EQ(shown.front().text, std::string("4"));
    CHECK_EQ(shown.back().text, std::string("9"));
}

TEST(chat_log_keeps_a_bounded_history)
{
    ChatLog log;
    for (std::size_t i = 0; i < ChatLog::k_capacity + 10; ++i)
    {
        log.add(line_at(0.0, std::to_string(i)));
    }
    CHECK_EQ(log.size(), ChatLog::k_capacity);
    CHECK_EQ(log.visible(0.0, true).back().text, std::to_string(ChatLog::k_capacity + 9));
}

TEST(chat_roster_reports_joins_and_leaves)
{
    ChatRoster roster;
    CHECK(roster.update({}).empty());
    CHECK(roster.update(Players{{PlayerId{1}, "Host"}, {PlayerId{2}, "Joel"}}).empty());
    auto changes = roster.update(Players{{PlayerId{1}, "Host"}, {PlayerId{2}, "Joel"}, {PlayerId{3}, "Sam"}});
    CHECK(changes.size() == 1 && changes[0].id == 3 && changes[0].joined && changes[0].name == "Sam");
    changes = roster.update(Players{{PlayerId{1}, "Host"}, {PlayerId{3}, "Sam"}});
    CHECK(changes.size() == 1 && changes[0].id == 2 && !changes[0].joined && changes[0].name == "Joel");
    roster.clear();
    CHECK(roster.update(Players{{PlayerId{1}, "Host"}}).empty());
}

TEST(chat_messages_check_their_text)
{
    CHECK(ChatSayMsg{"hi"}.valid());
    CHECK(!ChatSayMsg{""}.valid());
    CHECK(!ChatSayMsg{std::string(k_max_chat_bytes + 1, 'a')}.valid());
    CHECK(!(ChatLineMsg{k_no_player, "hi"}.valid()));
    CHECK(!ChatRefusedMsg{static_cast<ChatRefusal>(9)}.valid());

    const auto back = decode(encode(ChatLineMsg{3, "on my way"}));
    const auto* line = back ? std::get_if<ChatLineMsg>(&*back) : nullptr;
    CHECK(line && line->sender == 3 && line->text == "on my way");
    CHECK(!decode(encode(ChatSayMsg{""})).has_value());
}
