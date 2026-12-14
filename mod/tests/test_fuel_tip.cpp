#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/FuelTipSync.h"

#include <limits>

using namespace gsscoop::core;

TEST(fuel_tip_round_trip_and_checks)
{
    const FuelTipMsg msg{3, 12, 4.75f};
    const auto back = decode(encode(msg));
    const auto* m = back ? std::get_if<FuelTipMsg>(&*back) : nullptr;
    CHECK(m != nullptr);
    if (m)
    {
        CHECK(m->sender == 3 && m->station == 12 && m->amount == 4.75f);
    }
    CHECK(!decode(encode(FuelTipMsg{3, k_no_entity, 4.75f})).has_value());
    CHECK(!decode(encode(FuelTipMsg{3, 12, 0.f})).has_value());
    CHECK(!decode(encode(FuelTipMsg{3, 12, -1.f})).has_value());
    CHECK(!decode(encode(FuelTipMsg{3, 12, k_max_fuel_tip})).has_value());
    CHECK(!decode(encode(FuelTipMsg{3, 12, std::numeric_limits<float>::quiet_NaN()})).has_value());
    CHECK(!decode(encode(FuelTipMsg{3, 12, std::numeric_limits<float>::infinity()})).has_value());
}

TEST(fuel_tip_host_shows_a_clients_tip_and_relays_it)
{
    // The sender field is ignored on the host: player 3 can't claim player 2's tip.
    const TipRoute r = route_tip(true, k_host_player, 3, FuelTipMsg{2, 12, 1.5f});
    CHECK_EQ(r.earner, PlayerId{3});
    CHECK(r.show && r.relay);
}

TEST(fuel_tip_client_shows_the_earner_from_the_host)
{
    const TipRoute host_tip = route_tip(false, 2, k_host_player, FuelTipMsg{k_host_player, 12, 1.5f});
    CHECK_EQ(host_tip.earner, k_host_player);
    CHECK(host_tip.show && !host_tip.relay);
    const TipRoute other = route_tip(false, 2, k_host_player, FuelTipMsg{3, 12, 1.5f});
    CHECK_EQ(other.earner, PlayerId{3});
    CHECK(other.show && !other.relay);
}

TEST(fuel_tip_own_or_unknown_tips_are_not_shown_again)
{
    CHECK(!route_tip(false, 2, k_host_player, FuelTipMsg{2, 12, 1.5f}).show);
    CHECK(!route_tip(false, 2, k_host_player, FuelTipMsg{k_no_player, 12, 1.5f}).show);
    CHECK(!route_tip(true, k_host_player, k_host_player, FuelTipMsg{2, 12, 1.5f}).show);
    CHECK(!route_tip(true, k_host_player, 3, FuelTipMsg{3, 12, 0.f}).relay);
}

TEST(fuel_tip_queue_sends_own_tips_with_the_sender)
{
    TipQueue q;
    CHECK(q.local(12, 1.5f));
    CHECK(!q.local(k_no_entity, 1.5f));
    CHECK(!q.local(12, 0.f));
    CHECK(q.take_outgoing(k_no_player).empty()); // no id yet: kept
    const auto out = q.take_outgoing(2);
    CHECK_EQ(out.size(), std::size_t{1});
    CHECK(out[0].sender == 2 && out[0].station == 12 && out[0].amount == 1.5f);
    CHECK(q.take_outgoing(2).empty());
}

TEST(fuel_tip_queue_skips_popups_it_replays)
{
    TipQueue q;
    {
        const auto replaying = q.replay();
        CHECK(q.replaying());
        CHECK(!q.local(12, 1.5f));
    }
    CHECK(!q.replaying());
    CHECK(q.local(12, 1.5f));
}

TEST(fuel_tip_queues_are_capped_and_cleared)
{
    TipQueue q;
    for (std::size_t i = 0; i < TipQueue::k_max_queued; ++i)
    {
        CHECK(q.local(12, 1.f));
        CHECK(q.incoming(FuelTipMsg{3, 12, 1.f}));
    }
    CHECK(!q.local(12, 1.f));
    CHECK(!q.incoming(FuelTipMsg{3, 12, 1.f}));
    CHECK(!TipQueue{}.incoming(FuelTipMsg{k_no_player, 12, 1.f}));
    CHECK_EQ(q.take_incoming().size(), TipQueue::k_max_queued);
    CHECK(q.take_incoming().empty());
    q.clear();
    CHECK(q.take_outgoing(2).empty());
}

TEST(fuel_tip_text)
{
    CHECK(tip_text(2, 3, 1.2f) == "player 2 got a $1.20 tip at pump 3");
}
