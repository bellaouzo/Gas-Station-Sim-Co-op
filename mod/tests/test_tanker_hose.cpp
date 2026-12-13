#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/TankerHoseSync.h"

#include <set>
#include <string>

using namespace gsscoop::core;

namespace
{

const std::string k_magazine = "/Game/Blueprints/Buildings/FuelStation/FuelMagazine.FuelMagazine_C";

HoseState out(std::uint8_t extra = 0)
{
    return HoseState{static_cast<std::uint8_t>(k_hose_out | extra), k_magazine, {100.f, 200.f, 0.f}, {}, {}};
}

} // namespace

TEST(hose_host_sends_only_changes)
{
    HoseHost h;
    CHECK(h.observe(5, HoseState{}).has_value());
    CHECK(!h.observe(5, HoseState{}).has_value());
    const auto parked = h.observe(5, out());
    CHECK(parked.has_value());
    CHECK_EQ(parked->flags, std::uint8_t{k_hose_out});
    CHECK(parked->target == k_magazine);
    CHECK(!h.observe(5, out()).has_value());
    CHECK(h.observe(5, out(k_hose_pouring)).has_value());
    CHECK(h.observe(5, HoseState{}).has_value());
    CHECK(!h.observe(k_no_entity, out()).has_value());
}

TEST(hose_host_drops_gone_tankers_and_snapshots_the_rest)
{
    HoseHost h;
    h.observe(5, out());
    h.observe(6, HoseState{});
    CHECK_EQ(h.snapshot().size(), std::size_t{2});
    const auto gone = h.drop_missing(std::set<NetId>{6});
    CHECK_EQ(gone.size(), std::size_t{1});
    CHECK_EQ(gone[0].tanker, NetId{5});
    CHECK_EQ(gone[0].flags, std::uint8_t{k_hose_gone});
    CHECK_EQ(h.snapshot().size(), std::size_t{1});
    CHECK(h.observe(5, out()).has_value()); // a returning id is new again
}

TEST(hose_client_keeps_the_hosts_state)
{
    HoseClient c;
    c.on_msg(hose_msg(5, out(k_hose_pouring)));
    const HoseState* s = c.find(5);
    CHECK(s != nullptr);
    CHECK(s && same_hose(*s, out(k_hose_pouring)));
    c.on_msg(TankerHoseMsg{5, k_hose_gone, {}, {}, {}, {}});
    CHECK(c.find(5) == nullptr);
    CHECK(c.tankers().empty());
}

TEST(pour_watch_follows_the_tanker_fuel)
{
    PourWatch w;
    CHECK(!w.feed(100.f, 0.0));
    CHECK(!w.feed(100.f, 0.25));
    CHECK(w.feed(97.5f, 0.5));
    CHECK(w.feed(95.f, 0.75));
    CHECK(w.feed(95.f, 1.0)); // one quiet poll is not the end
    CHECK(!w.feed(95.f, 1.75));
    CHECK(!w.feed(96.f, 2.0)); // fuel going up is not a pour
}

TEST(valve_wait_needs_the_hose_in_the_station_tank_and_a_manual_valve)
{
    CHECK(waits_for_valve(out(), false));
    CHECK(waits_for_valve(out(k_hose_pouring), false));
    CHECK(!waits_for_valve(out(), true));
    CHECK(!waits_for_valve(HoseState{}, false));
    CHECK(!waits_for_valve(out(k_hose_gone), false));
    HoseState other = out();
    other.target = "/Game/Blueprints/Buildings/FuelStation/TrashMagazine.TrashMagazine_C";
    CHECK(!waits_for_valve(other, false));
    other.target = "FuelMagazine_C";
    CHECK(waits_for_valve(other, false));
}

TEST(tanker_hose_msg_checks)
{
    CHECK((TankerHoseMsg{5, k_hose_flags, k_magazine, {}, "/Game/S.S", {}}.valid()));
    CHECK(!(TankerHoseMsg{k_no_entity, 0, {}, {}, {}, {}}.valid()));
    CHECK(!(TankerHoseMsg{5, 8, {}, {}, {}, {}}.valid()));
    CHECK(!(TankerHoseMsg{5, 0, std::string(513, 'a'), {}, {}, {}}.valid()));
    CHECK(!(TankerHoseMsg{5, 0, {}, {3e6f, 0.f, 0.f}, {}, {}}.valid()));
    const auto r = decode(encode(Message{hose_msg(5, out(k_hose_pouring))}));
    const auto* m = r ? std::get_if<TankerHoseMsg>(&*r) : nullptr;
    CHECK(m != nullptr);
    CHECK(m && m->tanker == 5 && m->target == k_magazine && m->target_pos.y == 200.f);
    CHECK(direction_of<TankerHoseMsg>() == Direction::ToClient);
}
