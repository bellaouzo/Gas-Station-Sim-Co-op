#include "Check.h"
#include "core/Bytes.h"
#include "core/protocol/BuildingMessages.h"
#include "core/sync/DecorationSync.h"

#include <string>
#include <utility>
#include <vector>

using namespace gsscoop::core;

namespace
{

using Names = std::vector<std::string>;

} // namespace

TEST(decoration_toggle_arg_round_trip)
{
    const auto hide = decode_toggle_arg(encode_toggle_arg({"Decoration_Fountain", true}));
    CHECK(hide.has_value());
    CHECK(*hide == (DecorationToggle{"Decoration_Fountain", true}));
    const auto show = decode_toggle_arg(encode_toggle_arg({"Decoration_Picnic", false}));
    CHECK(show.has_value());
    CHECK(!show->hidden);
}

TEST(decoration_toggle_arg_rejects_bad_input)
{
    CHECK(!decode_toggle_arg(encode_toggle_arg({"", true})).has_value());
    Bytes two = encode_toggle_arg({"Decoration_Fountain", true});
    two.back() = 2;
    CHECK(!decode_toggle_arg(two).has_value());
    Bytes extra = encode_toggle_arg({"Decoration_Fountain", false});
    extra.push_back(0);
    CHECK(!decode_toggle_arg(extra).has_value());
    Bytes cut = encode_toggle_arg({"Decoration_Fountain", false});
    cut.pop_back();
    CHECK(!decode_toggle_arg(cut).has_value());
}

TEST(decorations_hidden_message_rejects_empty_names)
{
    const auto valid = [](Names maps) { return DecorationsHiddenMsg{std::move(maps)}.valid(); };
    CHECK(valid({}));
    CHECK(valid({"A", "B"}));
    CHECK(!valid({"A", ""}));
    CHECK(!valid(Names(k_max_hidden_decorations + 1, "A")));
}

TEST(normalize_hidden_sorts_and_drops_duplicates)
{
    CHECK(normalize_hidden({"C", "", "A", "C", "B"}) == (Names{"A", "B", "C"}));
    Names many;
    for (int i = 0; i < 300; ++i)
    {
        many.push_back("D" + std::to_string(1000 + i));
    }
    CHECK_EQ(normalize_hidden(many).size(), k_max_hidden_decorations);
}

TEST(hidden_changes_hides_and_shows)
{
    const Names host{"A", "C"};
    const Names local{"B", "C"};
    const auto out = hidden_changes(host, local);
    CHECK_EQ(out.size(), std::size_t{2});
    CHECK(out[0] == (DecorationToggle{"A", true}));
    CHECK(out[1] == (DecorationToggle{"B", false}));
    CHECK(hidden_changes(host, local, {"A", "B"}).empty());
    CHECK(hidden_changes(host, host).empty());
}

TEST(hidden_follower_first_reading_is_the_baseline)
{
    HiddenFollower f;
    CHECK(f.local({"A"}).empty());
    CHECK(f.local({"A"}).empty());
}

TEST(hidden_follower_reports_the_players_toggle_once)
{
    HiddenFollower f;
    f.on_host({"A"});
    CHECK(f.take_due({"A"}).empty());
    CHECK(f.local({"A"}).empty());
    const auto out = f.local({"A", "B"});
    CHECK_EQ(out.size(), std::size_t{1});
    CHECK(out[0] == (DecorationToggle{"B", true}));
    CHECK(f.asking("B"));
    CHECK(f.local({"A", "B"}).empty());
    const auto shown = f.local({"B"});
    CHECK_EQ(shown.size(), std::size_t{1});
    CHECK(shown[0] == (DecorationToggle{"A", false}));
}

TEST(hidden_follower_skips_what_the_host_already_has)
{
    HiddenFollower f;
    f.on_host({"A"});
    CHECK(f.local({}).empty());
    // The host's MapUnlocked or list got here first and this game followed it.
    CHECK(f.local({"A"}).empty());
    f.on_host({});
    CHECK(f.local({}).empty());
}

TEST(hidden_follower_does_not_put_back_a_toggle_being_asked_for)
{
    HiddenFollower f;
    f.on_host({});
    CHECK(f.local({}).empty());
    CHECK_EQ(f.local({"A"}).size(), std::size_t{1});
    // An older host list arrives while the request is out.
    f.on_host({});
    CHECK(f.take_due({"A"}).empty());
}

TEST(hidden_follower_accepted_toggle_joins_the_host_list)
{
    HiddenFollower f;
    f.on_host({});
    CHECK(f.take_due({}).empty());
    CHECK(f.local({}).empty());
    CHECK_EQ(f.local({"A"}).size(), std::size_t{1});
    f.answered({"A", true}, true);
    CHECK(!f.asking("A"));
    CHECK(f.host().has_value());
    CHECK(*f.host() == (Names{"A"}));
    CHECK(f.take_due({"A"}).empty());
}

TEST(hidden_follower_refused_toggle_is_put_back)
{
    HiddenFollower f;
    f.on_host({"A"});
    CHECK(f.take_due({"A"}).empty());
    CHECK(f.local({"A"}).empty());
    CHECK_EQ(f.local({}).size(), std::size_t{1});
    f.answered({"A", false}, false);
    const auto due = f.take_due({});
    CHECK_EQ(due.size(), std::size_t{1});
    CHECK(due[0] == (DecorationToggle{"A", true}));
    CHECK(f.take_due({}).empty());
}

TEST(hidden_follower_rebase_hides_the_mods_own_changes)
{
    HiddenFollower f;
    CHECK(f.local({}).empty());
    f.on_host({"A", "B"});
    const auto due = f.take_due({});
    CHECK_EQ(due.size(), std::size_t{2});
    f.rebase({"B", "A"});
    CHECK(f.local({"A", "B"}).empty());
}

TEST(hidden_follower_without_host_list_still_reports)
{
    HiddenFollower f;
    CHECK(f.local({}).empty());
    CHECK_EQ(f.local({"A"}).size(), std::size_t{1});
    CHECK(f.take_due({"A"}).empty());
    f.clear();
    CHECK(!f.host().has_value());
    CHECK(!f.asking("A"));
}
