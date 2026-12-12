#include "Check.h"
#include "core/sync/KeyPickupSync.h"

#include <string>

using namespace gsscoop::core;

namespace
{

const KeyPickup k_can{"/Game/Maps/DemoMapka.DemoMapka:PersistentLevel.PickUpItem_JerryCan_2",
                      "/Game/Blueprints/KeyItems/JerryCan_BP.JerryCan_BP_C"};
const KeyPickup k_key{"/Game/Maps/DemoMapka.DemoMapka:PersistentLevel.PickUpItem_Key_2", "/Game/K.K_C"};

} // namespace

TEST(key_pickup_counts_once)
{
    KeyPickupSync sync;
    CHECK(sync.take(k_can));
    CHECK(!sync.take(k_can));
    CHECK(sync.take(k_key));
    CHECK_EQ(sync.taken().size(), std::size_t{2});
    CHECK(sync.is_taken(k_can.pickup));
    CHECK(!sync.take(KeyPickup{"", "/Game/K.K_C"}));
}

TEST(key_pickup_receive_returns_only_new_entries)
{
    KeyPickupSync sync;
    auto fresh = sync.receive({k_can});
    CHECK_EQ(fresh.size(), std::size_t{1});
    fresh = sync.receive({k_can, k_key});
    CHECK_EQ(fresh.size(), std::size_t{1});
    CHECK(fresh[0] == k_key);
    CHECK(sync.receive({k_can, k_key}).empty());
}

TEST(key_pickup_reports_a_pickup_once)
{
    KeyPickupSync sync;
    CHECK(sync.report(k_can.pickup));
    CHECK(!sync.report(k_can.pickup));
    sync.receive({k_key});
    // the host's grant destroys the pickup here; that isn't this player's own pickup
    CHECK(!sync.report(k_key.pickup));
    sync.reset();
    CHECK(sync.report(k_can.pickup));
    CHECK(!sync.is_taken(k_key.pickup));
}

TEST(key_pickup_messages_reject_bad_values)
{
    CHECK((KeyPickupTakenMsg{k_can}.valid()));
    CHECK(!(KeyPickupTakenMsg{KeyPickup{k_can.pickup, ""}}.valid()));
    CHECK(!(KeyPickupTakenMsg{KeyPickup{std::string(300, 'a'), k_can.item}}.valid()));
    CHECK((KeyPickupsMsg{}.valid()));
    CHECK((KeyPickupsMsg{{k_can, k_key}}.valid()));
    CHECK(!(KeyPickupsMsg{{k_can, KeyPickup{}}}.valid()));
}
