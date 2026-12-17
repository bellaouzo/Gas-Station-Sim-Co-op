#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/FieldSync.h"

#include <optional>
#include <string>
#include <variant>
#include <vector>

using namespace gsscoop::core;

namespace
{

using Texts = std::vector<std::optional<std::string>>;

std::string text_of(const TextValue& v)
{
    return bytes_text(v.text);
}

} // namespace

TEST(mirror_split_names)
{
    const auto names = split_names(" FuelSellPrices, Other ,,Third ");
    CHECK_EQ(names.size(), std::size_t{3});
    if (names.size() == 3)
    {
        CHECK(names[0] == "FuelSellPrices");
        CHECK(names[1] == "Other");
        CHECK(names[2] == "Third");
    }
    CHECK(split_names("").empty());
    CHECK(split_names(" , ").empty());
}

TEST(mirror_due_once_per_period)
{
    FieldSync s;
    CHECK(s.due(0, 10.0, 1.0));
    CHECK(!s.due(0, 10.5, 1.0));
    CHECK(s.due(1, 10.5, 1.0)); // entries are scheduled separately
    CHECK(s.due(0, 11.0, 1.0));
    s.clear();
    CHECK(s.due(0, 11.1, 1.0));
}

TEST(mirror_entry_marked_due_is_read_before_its_period)
{
    FieldSync s;
    CHECK(s.due(0, 10.0, 1.0));
    CHECK(s.due(1, 10.0, 1.0));
    s.mark_due(0);
    CHECK(s.due(0, 10.1, 1.0));
    CHECK(!s.due(1, 10.1, 1.0));
    CHECK(!s.due(0, 10.2, 1.0)); // back on its period
    CHECK(s.due(0, 11.1, 1.0));
    s.mark_due(7); // one never read
    CHECK(s.due(7, 11.1, 1.0));
}

TEST(mirror_sends_only_changes)
{
    FieldSync s;
    auto first = s.changed(2, 7, Texts{"1.5", "A"});
    CHECK_EQ(first.size(), std::size_t{2});
    CHECK(s.changed(2, 7, Texts{"1.5", "A"}).empty());

    const auto second = s.changed(2, 7, Texts{"2.0", "A"});
    CHECK_EQ(second.size(), std::size_t{1});
    if (!second.empty())
    {
        CHECK_EQ(second[0].index, std::uint8_t{0});
        CHECK(text_of(second[0]) == "2.0");
    }
    // another object of the same entry has its own history
    CHECK_EQ(s.changed(2, 8, Texts{"2.0", "A"}).size(), std::size_t{2});
}

TEST(mirror_missing_reading_keeps_the_last_value)
{
    FieldSync s;
    s.changed(0, 0, Texts{"5", "B"});
    CHECK(s.changed(0, 0, Texts{std::nullopt, "B"}).empty());
    CHECK(s.changed(0, 0, Texts{"5", "B"}).empty());
}

TEST(mirror_skips_text_that_is_too_long)
{
    FieldSync s;
    std::vector<std::uint8_t> too_long;
    const auto out = s.changed(0, 0, Texts{std::string(k_max_mirror_text + 1, 'x'), "ok"}, &too_long);
    CHECK_EQ(out.size(), std::size_t{1});
    CHECK_EQ(too_long.size(), std::size_t{1});
    if (!too_long.empty())
    {
        CHECK_EQ(too_long[0], std::uint8_t{0});
    }
}

TEST(mirror_snapshot_has_every_sent_value)
{
    FieldSync s;
    s.changed(0, 0, Texts{"1", "2"});
    s.changed(0, 0, Texts{"3", "2"});
    s.changed(1, 9, Texts{"x"});
    const auto snap = s.snapshot();
    CHECK_EQ(snap.size(), std::size_t{2});
    if (snap.size() == 2)
    {
        CHECK_EQ(snap[0].entry, std::uint16_t{0});
        CHECK_EQ(snap[0].values.size(), std::size_t{2});
        if (snap[0].values.size() == 2)
        {
            CHECK(text_of(snap[0].values[0]) == "3");
            CHECK(text_of(snap[0].values[1]) == "2");
        }
        CHECK_EQ(snap[1].entity, NetId{9});
    }
}

TEST(mirror_prune_forgets_gone_objects)
{
    FieldSync s;
    s.changed(1, 5, Texts{"a"});
    s.changed(1, 6, Texts{"b"});
    s.changed(2, 5, Texts{"c"});
    s.prune(1, {6});
    const auto snap = s.snapshot();
    CHECK_EQ(snap.size(), std::size_t{2});
    // a gone object that comes back is sent again in full
    CHECK_EQ(s.changed(1, 5, Texts{"a"}).size(), std::size_t{1});
}

TEST(mirror_held_values_merge_newest_first)
{
    FieldSync s;
    CHECK(!s.holding());
    s.hold(FieldValuesMsg{3, 4, {TextValue{0, text_bytes("old")}, TextValue{1, text_bytes("keep")}}});
    s.hold(FieldValuesMsg{3, 4, {TextValue{0, text_bytes("new")}}});
    s.hold(FieldValuesMsg{3, 5, {TextValue{0, text_bytes("other")}}});
    CHECK(s.holding());
    const auto held = s.take_held();
    CHECK(!s.holding());
    CHECK_EQ(held.size(), std::size_t{2});
    if (!held.empty())
    {
        CHECK_EQ(held[0].values.size(), std::size_t{2});
        if (held[0].values.size() == 2)
        {
            CHECK(text_of(held[0].values[0]) == "new");
            CHECK(text_of(held[0].values[1]) == "keep");
        }
    }
}

TEST(mirror_host_values_keep_the_latest_of_each_field)
{
    FieldSync s;
    CHECK(s.host_values().empty());
    s.applied(FieldValuesMsg{1, 0, {TextValue{0, text_bytes("10.5")}, TextValue{1, text_bytes("2")}}});
    s.applied(FieldValuesMsg{1, 0, {TextValue{0, text_bytes("11.0")}}});
    const auto values = s.host_values();
    CHECK_EQ(values.size(), std::size_t{1});
    if (values.size() == 1 && values[0].values.size() == 2)
    {
        CHECK_EQ(values[0].entry, std::uint16_t{1});
        CHECK(text_of(values[0].values[0]) == "11.0");
        CHECK(text_of(values[0].values[1]) == "2");
    }
    s.clear();
    CHECK(s.host_values().empty());
}

TEST(mirror_messages_reject_long_text)
{
    FieldValuesMsg ok{1, 0, {TextValue{0, Bytes(k_max_mirror_text, 'a')}}};
    CHECK(decode(encode(ok)).has_value());
    FieldValuesMsg bad{1, 0, {TextValue{0, Bytes(k_max_mirror_text + 1, 'a')}}};
    CHECK(!decode(encode(bad)).has_value());
    ForwardedCallMsg call{2, 7, {TextValue{3, Bytes(k_max_mirror_text + 1, 'a')}}};
    CHECK(!decode(encode(call)).has_value());
}

TEST(mirror_messages_reach_clients_only)
{
    const Message values = FieldValuesMsg{1, 0, {TextValue{0, text_bytes("1.5")}}};
    const Message call = ForwardedCallMsg{2, 7, {}};
    CHECK(direction_of(values) == Direction::ToClient);
    CHECK(direction_of(call) == Direction::ToClient);
}
