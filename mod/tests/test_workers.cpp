#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/WorkerPairing.h"
#include "core/sync/WorkerRoster.h"

#include <cmath>
#include <functional>
#include <limits>
#include <string>
#include <variant>
#include <vector>

using namespace gsscoop::core;

namespace
{

const std::string k_cashier = "/Game/Blueprints/AICharacters/Employers/Employee_A.Employee_A_C";
const std::string k_cleaner = "/Game/Blueprints/AICharacters/Employers/Employee_B.Employee_B_C";

struct Ids
{
    NetId next{70};
    NetId operator()() { return next++; }
};

WorkerSpawnMsg spawn(const std::string& cls, std::uint8_t index = 0)
{
    WorkerSpawnMsg s;
    s.pawn_class = cls;
    s.name = "Pawn_" + std::to_string(index);
    s.index = index;
    s.fresh = true;
    s.pos = {100.f, 200.f, 30.f};
    return s;
}

WorkerHave have(EntityHandle handle, const std::string& cls, std::uint8_t index, Vec3 pos, const std::string& name = "")
{
    WorkerHave h;
    h.handle = handle;
    h.pawn_class = cls;
    h.index = index;
    h.pos = pos;
    h.name = name;
    return h;
}

WorkerWant want(NetId id, const std::string& cls, std::uint8_t index, Vec3 pos, const std::string& name = "")
{
    WorkerWant w;
    w.id = id;
    w.pawn_class = cls;
    w.index = index;
    w.pos = pos;
    w.name = name;
    return w;
}

EntityHandle handle_for(const std::vector<WorkerPair>& pairs, NetId id)
{
    for (const auto& p : pairs)
    {
        if (p.id == id)
        {
            return p.handle;
        }
    }
    return 0;
}

} // namespace

TEST(workers_roster_announces_each_pawn_once)
{
    WorkerRoster roster;
    Ids ids;
    const auto first = roster.add(1000, spawn(k_cashier), std::ref(ids));
    CHECK(first.has_value());
    CHECK_EQ(first->id, NetId{70});
    CHECK(!roster.add(1000, spawn(k_cashier), std::ref(ids)).has_value());
    CHECK(roster.add(2000, spawn(k_cleaner, 1), std::ref(ids)).has_value());
    CHECK_EQ(roster.size(), std::size_t{2});
    CHECK_EQ(roster.id_of(2000), NetId{71});
    CHECK_EQ(roster.id_of(3000), k_no_entity);
}

TEST(workers_roster_remove_frees_the_handle)
{
    WorkerRoster roster;
    Ids ids;
    roster.add(1000, spawn(k_cashier), std::ref(ids));
    CHECK_EQ(roster.remove(1000), NetId{70});
    CHECK_EQ(roster.remove(1000), k_no_entity);
    CHECK_EQ(roster.size(), std::size_t{0});
    // the address comes back for a new pawn
    const auto again = roster.add(1000, spawn(k_cashier), std::ref(ids));
    CHECK(again.has_value());
    CHECK_EQ(again->id, NetId{71});
}

TEST(workers_hired_after_the_first_scan_are_fresh)
{
    WorkerRoster roster;
    Ids ids;
    const auto there = roster.add(1000, spawn(k_cashier), std::ref(ids));
    CHECK(!there->fresh); // in the save a joiner loads
    roster.settle();
    const auto hired = roster.add(2000, spawn(k_cashier, 1), std::ref(ids));
    CHECK(hired->fresh);
    roster.clear();
    CHECK(!roster.add(3000, spawn(k_cashier), std::ref(ids))->fresh); // a new session starts unsettled
}

TEST(workers_snapshot_is_not_fresh)
{
    WorkerRoster roster;
    Ids ids;
    roster.settle();
    const auto live = roster.add(1000, spawn(k_cashier), std::ref(ids));
    CHECK(live->fresh);
    const auto snap = roster.snapshot();
    CHECK_EQ(snap.size(), std::size_t{1});
    CHECK(!snap[0].fresh);
    CHECK_EQ(snap[0].pawn_class, k_cashier);
}

TEST(workers_client_roster_mirrors_spawn_and_gone)
{
    WorkerRoster client;
    WorkerSpawnMsg s = spawn(k_cashier);
    s.id = 9;
    CHECK(client.on_spawn(s));
    CHECK(!client.on_spawn(s)); // a repeat doesn't count as new
    CHECK(client.find(9) != nullptr);
    CHECK(client.on_gone(9));
    CHECK(!client.on_gone(9));
    CHECK(client.find(9) == nullptr);
}

TEST(workers_pairing_takes_the_same_class_only)
{
    const auto pairs = pair_workers({want(5, k_cashier, 0, {})}, {have(11, k_cleaner, 0, {})});
    CHECK(pairs.empty());
}

TEST(workers_pairing_prefers_the_same_index_over_distance)
{
    const std::vector<WorkerWant> wants{want(5, k_cashier, 2, {1000.f, 0.f, 0.f})};
    const std::vector<WorkerHave> haves{have(11, k_cashier, 0, {1000.f, 0.f, 0.f}),
                                        have(12, k_cashier, 2, {-5000.f, 0.f, 0.f})};
    CHECK_EQ(handle_for(pair_workers(wants, haves), 5), EntityHandle{12});
}

TEST(workers_pairing_prefers_the_same_name_over_index)
{
    const std::vector<WorkerWant> wants{want(5, k_cashier, 1, {}, "Employee_A_C_7")};
    const std::vector<WorkerHave> haves{have(11, k_cashier, 1, {}, "Employee_A_C_3"),
                                        have(12, k_cashier, 4, {}, "Employee_A_C_7")};
    CHECK_EQ(handle_for(pair_workers(wants, haves), 5), EntityHandle{12});
}

TEST(workers_pairing_falls_back_to_the_nearest)
{
    const std::vector<WorkerWant> wants{want(5, k_cashier, k_no_roster_index, {100.f, 0.f, 0.f})};
    const std::vector<WorkerHave> haves{have(11, k_cashier, k_no_roster_index, {900.f, 0.f, 0.f}),
                                        have(12, k_cashier, k_no_roster_index, {150.f, 0.f, 0.f})};
    CHECK_EQ(handle_for(pair_workers(wants, haves), 5), EntityHandle{12});
}

TEST(workers_pairing_uses_each_copy_once)
{
    const std::vector<WorkerWant> wants{want(5, k_cashier, 0, {}), want(6, k_cashier, 1, {})};
    const std::vector<WorkerHave> one{have(11, k_cashier, 0, {})};
    const auto single = pair_workers(wants, one);
    CHECK_EQ(single.size(), std::size_t{1});
    CHECK_EQ(single[0].id, NetId{5}); // the better match gets it; the other worker gets a replica

    const std::vector<WorkerHave> two{have(11, k_cashier, 0, {}), have(12, k_cashier, 1, {})};
    const auto both = pair_workers(wants, two);
    CHECK_EQ(both.size(), std::size_t{2});
    CHECK_EQ(handle_for(both, 5), EntityHandle{11});
    CHECK_EQ(handle_for(both, 6), EntityHandle{12});
}

TEST(workers_pairing_leaves_a_worker_hired_after_the_save_unpaired)
{
    // the save holds the cashier only; the host later hired a cleaner
    const std::vector<WorkerWant> wants{want(5, k_cashier, 0, {}), want(6, k_cleaner, 1, {})};
    const auto pairs = pair_workers(wants, {have(11, k_cashier, 0, {})});
    CHECK_EQ(pairs.size(), std::size_t{1});
    CHECK_EQ(handle_for(pairs, 6), EntityHandle{0});
}

TEST(workers_messages_reject_bad_values)
{
    WorkerSpawnMsg ok = spawn(k_cashier);
    ok.id = 5;
    CHECK(ok.valid());
    WorkerSpawnMsg bad = ok;
    bad.id = k_no_entity;
    CHECK(!bad.valid());
    bad = ok;
    bad.pawn_class.clear();
    CHECK(!bad.valid());
    bad = ok;
    bad.pos.x = std::numeric_limits<float>::quiet_NaN();
    CHECK(!bad.valid());
    bad = ok;
    bad.pos.z = 5.0e9f;
    CHECK(!bad.valid());
    bad = ok;
    bad.rot.yaw = std::numeric_limits<float>::infinity();
    CHECK(!bad.valid());
    CHECK(!(WorkerGoneMsg{k_no_entity}.valid()));
    CHECK((WorkerGoneMsg{4}.valid()));
}

TEST(workers_spawn_round_trips_and_goes_to_clients)
{
    WorkerSpawnMsg s = spawn(k_cashier, 3);
    s.id = 12;
    s.rot = {0.f, 135.f, 0.f};
    const auto back = decode(encode(Message{s}));
    CHECK(back.has_value());
    const auto* got = std::get_if<WorkerSpawnMsg>(&*back);
    CHECK(got != nullptr);
    CHECK_EQ(got->id, NetId{12});
    CHECK_EQ(got->pawn_class, k_cashier);
    CHECK_EQ(got->name, std::string("Pawn_3"));
    CHECK_EQ(got->index, std::uint8_t{3});
    CHECK(got->fresh);
    CHECK_EQ(got->rot.yaw, 135.f);
    CHECK(direction_of(Message{s}) == Direction::ToClient);
    CHECK(direction_of(Message{WorkerGoneMsg{12}}) == Direction::ToClient);
    CHECK(static_cast<int>(type_of(Message{s})) == 218);
    CHECK(static_cast<int>(type_of(Message{WorkerGoneMsg{12}})) == 219);
}
