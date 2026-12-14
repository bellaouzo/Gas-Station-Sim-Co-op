#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/ThiefSync.h"

#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

ThiefItem cola(std::int32_t amount = 12)
{
    return ThiefItem{"Cola", "/Game/UI/Icons/Cola.Cola", amount};
}

ThiefLootMsg note(std::int32_t amount = 12)
{
    return ThiefLootMsg{{cola(amount)}};
}

} // namespace

TEST(thief_messages_check_their_fields)
{
    CHECK(note().valid());
    CHECK(!ThiefLootMsg{}.valid()); // nothing taken
    CHECK(!cola(0).valid());
    CHECK(!cola(-3).valid());
    CHECK(!cola(k_max_thief_amount + 1).valid());
    CHECK((ThiefItem{"Chips", "", 2}.valid())); // no icon is fine
    CHECK(!(ThiefItem{"", "", 2}.valid()));
    CHECK(!(ThiefItem{std::string(k_max_thief_text + 1, 'x'), "", 2}.valid()));
    ThiefLootMsg big;
    big.items.assign(k_max_thief_items + 1, cola());
    CHECK(!big.valid());
}

TEST(thief_messages_round_trip)
{
    const ThiefLootMsg sent{{cola(12), ThiefItem{"Chips", "", 3}}};
    const auto back = decode(encode(sent));
    CHECK(back && std::holds_alternative<ThiefLootMsg>(*back));
    const auto& got = std::get<ThiefLootMsg>(*back);
    CHECK(got.items == sent.items);
    // a bad line fails the whole note
    CHECK(!decode(encode(ThiefLootMsg{{cola(12), cola(0)}})));
}

TEST(thief_host_note_keeps_only_valid_lines)
{
    CHECK(!thief_loot({}));
    CHECK(!thief_loot({cola(0), ThiefItem{"", "", 4}}));
    const auto one = thief_loot({cola(0), cola(5), ThiefItem{"Chips", "", 2}});
    CHECK(one && one->items.size() == 2 && one->items[0].amount == 5);
    CHECK_EQ(thief_total(*one), 7);
    const auto many = thief_loot(std::vector<ThiefItem>(k_max_thief_items + 10, cola(1)));
    CHECK(many && many->items.size() == k_max_thief_items && many->valid());
}

TEST(thief_client_waits_for_a_free_player)
{
    ThiefNotes notes;
    CHECK(notes.push(note(4), 10.0));
    CHECK(!notes.take(11.0, false, false)); // in a minigame
    CHECK(!notes.take(11.0, true, true));   // another note open
    CHECK(notes.waiting() == 1);
    const auto shown = notes.take(12.0, true, false);
    CHECK(shown && shown->items[0].amount == 4);
    CHECK(notes.waiting() == 0 && !notes.take(13.0, true, false));
}

TEST(thief_client_shows_notes_in_order_one_at_a_time)
{
    ThiefNotes notes;
    notes.push(note(1), 1.0);
    notes.push(note(2), 2.0);
    const auto first = notes.take(3.0, true, false);
    CHECK(first && first->items[0].amount == 1);
    CHECK(!notes.take(3.0, true, true));
    const auto second = notes.take(4.0, true, false);
    CHECK(second && second->items[0].amount == 2);
}

TEST(thief_client_drops_notes_that_wait_too_long_or_overflow)
{
    ThiefNotes notes;
    for (std::size_t i = 0; i < k_max_thief_notes; ++i)
    {
        CHECK(notes.push(note(), 0.0));
    }
    CHECK(!notes.push(note(), 0.0));
    CHECK(!notes.push(ThiefLootMsg{}, 0.0));
    CHECK(notes.dropped() == 2);
    CHECK(!notes.take(k_thief_note_wait + 1.0, false, false)); // the old ones go, even while busy
    CHECK(notes.waiting() == 0 && notes.dropped() == 2 + k_max_thief_notes);
    CHECK(notes.push(note(9), k_thief_note_wait + 1.0));
    const auto kept = notes.take(k_thief_note_wait + 2.0, true, false);
    CHECK(kept && kept->items[0].amount == 9);
    notes.clear();
    CHECK(notes.waiting() == 0 && notes.dropped() == 0);
}
