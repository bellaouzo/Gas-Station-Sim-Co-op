#include "Check.h"
#include "core/sync/LiftRestore.h"

using namespace gsscoop::core;

namespace
{

constexpr NetId k_lift = 30;
constexpr NetId k_car = 41;

std::vector<LiftSeen> one(NetId car, bool stranded)
{
    return {LiftSeen{k_lift, car, stranded}};
}

} // namespace

TEST(lift_restore_waits_before_picking_up_a_lift)
{
    LiftRestore restore;
    CHECK(restore.due(one(k_car, true), 10.0).empty());
    CHECK(restore.due(one(k_car, true), 10.0 + LiftRestore::k_wait - 0.1).empty());
    const auto due = restore.due(one(k_car, true), 10.0 + LiftRestore::k_wait);
    CHECK_EQ(due.size(), std::size_t{1});
    CHECK_EQ(due[0], k_lift);
}

TEST(lift_restore_names_a_lift_once_per_car)
{
    LiftRestore restore;
    restore.due(one(k_car, true), 0.0);
    CHECK_EQ(restore.due(one(k_car, true), LiftRestore::k_wait).size(), std::size_t{1});
    CHECK(restore.due(one(k_car, true), LiftRestore::k_wait + 1.0).empty());
    CHECK(restore.due(one(k_car, true), 100.0).empty());
    // another car on the same lift starts its own wait
    CHECK(restore.due(one(k_car + 1, true), 101.0).empty());
    CHECK_EQ(restore.due(one(k_car + 1, true), 101.0 + LiftRestore::k_wait).size(), std::size_t{1});
}

TEST(lift_restore_a_lift_that_recovers_starts_over)
{
    LiftRestore restore;
    restore.due(one(k_car, true), 0.0);
    CHECK(restore.due(one(k_car, false), 3.0).empty());
    CHECK_EQ(restore.size(), std::size_t{0});
    CHECK(restore.due(one(k_car, true), 4.0).empty());
    CHECK(restore.due(one(k_car, true), 4.0 + LiftRestore::k_wait - 0.1).empty());
    CHECK_EQ(restore.due(one(k_car, true), 4.0 + LiftRestore::k_wait).size(), std::size_t{1});
}

TEST(lift_restore_forgets_lifts_no_longer_seen)
{
    LiftRestore restore;
    restore.due({LiftSeen{k_lift, k_car, true}, LiftSeen{k_lift + 1, k_car + 1, true}}, 0.0);
    CHECK_EQ(restore.size(), std::size_t{2});
    const auto due = restore.due({LiftSeen{k_lift + 1, k_car + 1, true}}, LiftRestore::k_wait);
    CHECK_EQ(due.size(), std::size_t{1});
    CHECK_EQ(due[0], k_lift + 1);
    CHECK_EQ(restore.size(), std::size_t{1});
    restore.clear();
    CHECK_EQ(restore.size(), std::size_t{0});
}
