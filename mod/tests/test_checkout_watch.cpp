#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/CheckoutFeed.h"
#include "core/sync/CheckoutView.h"

#include <optional>
#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

const std::string k_chips = "/Game/Blueprints/Items/Food/Food_5.Food_5_C";
const std::string k_soda = "/Game/Blueprints/Items/SoftDrinks/SoftDrink_2.SoftDrink_2_C";
constexpr NetId k_register = 12;

BeltReading item(EntityHandle key, const std::string& product, float x)
{
    return BeltReading{key, product, 0.8f, Vec3{x, 0.f, 90.f}, Rot3{}, 0};
}

RegisterReading reading(std::vector<BeltReading> items, CheckoutCounters counters = {3, 0, 0})
{
    return RegisterReading{k_register, counters, std::move(items)};
}

std::vector<CheckoutStep> steps(const std::vector<CheckoutEventMsg>& events)
{
    std::vector<CheckoutStep> out;
    for (const auto& e : events)
    {
        out.push_back(e.step);
    }
    return out;
}

std::vector<BeltChange> apply(CheckoutView& view, PlayerId from, const std::vector<CheckoutEventMsg>& events,
                              double now)
{
    std::vector<BeltChange> all;
    for (const auto& e : events)
    {
        for (auto& c : view.on_event(from, e, now))
        {
            all.push_back(c);
        }
    }
    return all;
}

} // namespace

TEST(checkout_feed_streams_a_checkout_item_by_item)
{
    CheckoutFeed feed;
    feed.read(reading({}), 0.0);
    CHECK(feed.active());
    CHECK(steps(feed.take_events()) == std::vector<CheckoutStep>{CheckoutStep::Begin});
    CHECK(!feed.take_poses());

    feed.read(reading({item(100, k_chips, 10.f)}), 0.1);
    auto events = feed.take_events();
    CHECK(steps(events) == std::vector<CheckoutStep>{CheckoutStep::ItemAdded});
    CHECK_EQ(events[0].product, k_chips);
    CHECK_NEAR(events[0].scale, 0.8f, 1e-6);
    const std::uint16_t slot = events[0].slot;
    auto poses = feed.take_poses();
    CHECK(poses.has_value());
    CHECK_EQ(poses->station, k_register);
    CHECK_EQ(poses->items.size(), std::size_t{1});
    CHECK_EQ(poses->items[0].slot, slot);

    // still: nothing to send until the keepalive
    feed.read(reading({item(100, k_chips, 10.f)}), 0.2);
    CHECK(feed.take_events().empty());
    CHECK(!feed.take_poses());
    feed.read(reading({item(100, k_chips, 10.f)}), 1.3);
    CHECK(feed.take_poses().has_value());

    feed.read(reading({item(100, k_chips, 25.f)}, {3, 1, 0}), 1.4);
    CHECK(steps(feed.take_events()) == std::vector<CheckoutStep>{CheckoutStep::Counters});
    CHECK(feed.take_poses().has_value());

    feed.read(std::nullopt, 1.5);
    events = feed.take_events();
    CHECK(steps(events) == std::vector<CheckoutStep>{CheckoutStep::End});
    CHECK_EQ(events[0].counters.scanned, std::uint16_t{1});
    CHECK(!feed.active());
    feed.read(std::nullopt, 1.6);
    CHECK(feed.take_events().empty());
}

TEST(checkout_feed_tells_a_failed_product_from_one_taken_away)
{
    CheckoutFeed feed;
    feed.read(reading({item(1, k_chips, 0.f), item(2, k_soda, 5.f), item(3, k_soda, 9.f)}), 0.0);
    feed.take_events();
    feed.read(reading({item(1, k_chips, 0.f), item(3, k_soda, 9.f)}, {3, 0, 1}), 0.1);
    auto events = feed.take_events();
    CHECK(steps(events) == (std::vector<CheckoutStep>{CheckoutStep::ItemGone, CheckoutStep::Counters}));
    CHECK_EQ(events[0].outcome, k_item_failed);
    feed.read(reading({item(1, k_chips, 0.f)}, {3, 0, 1}), 0.2);
    events = feed.take_events();
    CHECK(steps(events) == std::vector<CheckoutStep>{CheckoutStep::ItemGone});
    CHECK_EQ(events[0].outcome, k_item_removed);
}

TEST(checkout_feed_repeats_everything_for_late_joiners)
{
    CheckoutFeed feed;
    feed.read(reading({item(1, k_chips, 0.f), item(2, k_soda, 5.f)}), 0.0);
    feed.take_events();
    feed.read(reading({item(1, k_chips, 0.f), item(2, k_soda, 5.f)}), CheckoutFeed::k_refresh + 0.1);
    CHECK(steps(feed.take_events()) ==
          (std::vector<CheckoutStep>{CheckoutStep::Begin, CheckoutStep::ItemAdded, CheckoutStep::ItemAdded}));
}

TEST(checkout_feed_another_register_ends_the_first)
{
    CheckoutFeed feed;
    feed.read(reading({item(1, k_chips, 0.f)}), 0.0);
    feed.take_events();
    RegisterReading other = reading({item(1, k_chips, 0.f)});
    other.station = 13;
    feed.read(other, 0.1);
    const auto events = feed.take_events();
    CHECK(steps(events) ==
          (std::vector<CheckoutStep>{CheckoutStep::End, CheckoutStep::Begin, CheckoutStep::ItemAdded}));
    CHECK_EQ(events[0].station, k_register);
    CHECK_EQ(events[1].station, NetId{13});
}

TEST(checkout_view_follows_the_stream)
{
    CheckoutFeed feed;
    CheckoutView view;
    feed.read(reading({item(1, k_chips, 0.f)}), 0.0);
    auto changes = apply(view, 2, feed.take_events(), 0.0);
    CHECK_EQ(changes.size(), std::size_t{1});
    CHECK(changes[0].kind == BeltChange::Kind::Add);
    CHECK_EQ(changes[0].product, k_chips);
    CHECK_EQ(view.activity(2), std::string("Checkout: 0 of 3 scanned"));

    const auto poses = feed.take_poses();
    CHECK_EQ(view.on_items(2, *poses, 0.0).size(), std::size_t{1});
    CHECK(view.on_items(2, *poses, 0.1).empty()); // same seq again

    // the refresh repeats what the watcher has: no change
    feed.read(reading({item(1, k_chips, 0.f)}), CheckoutFeed::k_refresh + 0.1);
    CHECK(apply(view, 2, feed.take_events(), 5.1).empty());

    feed.read(reading({}, {3, 0, 1}), 5.2);
    changes = apply(view, 2, feed.take_events(), 5.2);
    CHECK_EQ(changes.size(), std::size_t{1});
    CHECK(changes[0].kind == BeltChange::Kind::Remove);
    CHECK(changes[0].failed);
    CHECK_EQ(view.activity(2), std::string("Checkout: 0 of 3 scanned, 1 missed"));

    feed.read(std::nullopt, 5.3);
    changes = apply(view, 2, feed.take_events(), 5.3);
    CHECK_EQ(changes.size(), std::size_t{1});
    CHECK(changes[0].kind == BeltChange::Kind::Clear);
    CHECK(view.belt(2) == nullptr);
    CHECK(view.activity(2).empty());
}

TEST(checkout_belt_running_reaches_the_watcher)
{
    CheckoutFeed feed;
    CheckoutView view;
    feed.read(reading({item(1, k_chips, 0.f)}), 0.0);
    apply(view, 2, feed.take_events(), 0.0);
    CHECK(view.belt(2) && !view.belt(2)->counters.belt);

    feed.read(reading({item(1, k_chips, 0.f)}, {3, 0, 0, true}), 0.1);
    auto events = feed.take_events();
    CHECK(steps(events) == std::vector<CheckoutStep>{CheckoutStep::Counters});
    apply(view, 2, events, 0.1);
    CHECK(view.belt(2)->counters.belt);
    CHECK_EQ(view.activity(2), std::string("Checkout: 0 of 3 scanned")); // the tag doesn't change

    feed.read(reading({item(1, k_chips, 0.f)}), 0.2);
    apply(view, 2, feed.take_events(), 0.2);
    CHECK(!view.belt(2)->counters.belt);

    // ending with Shift held: the belt goes with the checkout
    feed.read(reading({item(1, k_chips, 0.f)}, {3, 0, 0, true}), 0.3);
    apply(view, 2, feed.take_events(), 0.3);
    feed.read(std::nullopt, 0.4);
    apply(view, 2, feed.take_events(), 0.4);
    CHECK(view.belt(2) == nullptr);
}

TEST(checkout_view_joiner_starts_from_the_next_item)
{
    CheckoutView view;
    CheckoutItemsMsg poses{2, k_register, 5, 1.0, {BeltItemPose{4, 0, {}, {}}}};
    CHECK(view.on_items(2, poses, 1.0).empty()); // nothing known yet

    CheckoutEventMsg added{2, k_register, CheckoutStep::ItemAdded, 4, k_soda, 1.f, k_item_removed, {5, 1, 0}};
    CHECK_EQ(view.on_event(2, added, 1.1).size(), std::size_t{1});
    poses.seq = 6;
    CHECK_EQ(view.on_items(2, poses, 1.2).size(), std::size_t{1});
    // poses for another register are someone else's business
    poses.seq = 7;
    poses.station = 99;
    CHECK(view.on_items(2, poses, 1.3).empty());
}

TEST(checkout_view_clears_quiet_and_leaving_players)
{
    CheckoutView view;
    CheckoutEventMsg added{2, k_register, CheckoutStep::ItemAdded, 1, k_chips, 1.f, k_item_removed, {1, 0, 0}};
    view.on_event(2, added, 0.0);
    view.on_event(3, added, 0.0);
    CHECK(view.expire(1.0).empty());
    view.on_event(3, added, 5.0);
    const auto quiet = view.expire(CheckoutView::k_belt_quiet_for + 1.0);
    CHECK_EQ(quiet.size(), std::size_t{1});
    CHECK_EQ(quiet[0].player, PlayerId{2});
    CHECK(quiet[0].kind == BeltChange::Kind::Clear);
    const auto left = view.drop_player(3);
    CHECK_EQ(left.size(), std::size_t{1});
    CHECK(view.belts().empty());
}

TEST(checkout_view_new_register_clears_the_old_copies)
{
    CheckoutView view;
    CheckoutEventMsg added{2, k_register, CheckoutStep::ItemAdded, 1, k_chips, 1.f, k_item_removed, {1, 0, 0}};
    view.on_event(2, added, 0.0);
    added.station = 13;
    const auto changes = view.on_event(2, added, 0.1);
    CHECK_EQ(changes.size(), std::size_t{2});
    CHECK(changes[0].kind == BeltChange::Kind::Clear);
    CHECK(changes[1].kind == BeltChange::Kind::Add);
    // an End for the old register is late and changes nothing
    CheckoutEventMsg end{2, k_register, CheckoutStep::End};
    CHECK(view.on_event(2, end, 0.2).empty());
    CHECK(view.belt(2) != nullptr);
}

TEST(fuel_feed_runs_and_ends)
{
    FuelFeed feed;
    CHECK(!feed.read(std::nullopt));
    auto msg = feed.read(FuelFeed::Fill{5, 2.5f, 40.f});
    CHECK(msg && msg->active);
    CHECK_EQ(msg->station, NetId{5});
    msg = feed.read(FuelFeed::Fill{5, 1e30f, -3.f});
    CHECK(msg && msg->valid());
    msg = feed.read(std::nullopt);
    CHECK(msg && !msg->active);
    CHECK_EQ(msg->station, NetId{5});
    CHECK(!feed.read(std::nullopt));
}

TEST(fuel_view_drops_late_and_quiet_fills)
{
    CheckoutView view;
    CHECK(view.on_fuel(2, FuelProgressMsg{2, 5, 1, true, 3.f, 40.f}, 0.0));
    CHECK_EQ(view.activity(2), std::string("Fuelling: 3.0 of 40.0 L"));
    CHECK(view.on_fuel(2, FuelProgressMsg{2, 5, 3, false, 39.5f, 40.f}, 0.5));
    CHECK(view.fill(2) == nullptr);
    CHECK(!view.on_fuel(2, FuelProgressMsg{2, 5, 2, true, 20.f, 40.f}, 0.6)); // late, after the end
    CHECK(view.fill(2) == nullptr);
    view.on_fuel(2, FuelProgressMsg{2, 5, 4, true, 1.f, 0.f}, 1.0);
    CHECK_EQ(view.activity(2), std::string("Fuelling: 1.0 L"));
    view.expire(1.0 + CheckoutView::k_fuel_quiet_for + 0.1);
    CHECK(view.fill(2) == nullptr);
}

TEST(checkout_watch_messages_go_both_ways)
{
    CHECK(direction_of<CheckoutEventMsg>() == Direction::Both);
    CHECK(direction_of<CheckoutItemsMsg>() == Direction::Both);
    CHECK(direction_of<FuelProgressMsg>() == Direction::Both);
    CHECK(!CheckoutEventMsg{}.valid());
    const FuelProgressMsg no_seq{2, 5, 0, true, 1.f, 1.f};
    CHECK(!no_seq.valid());
    CheckoutEventMsg bad_scale{2, k_register, CheckoutStep::Begin};
    bad_scale.scale = 0.f;
    CHECK(!bad_scale.valid());
}
