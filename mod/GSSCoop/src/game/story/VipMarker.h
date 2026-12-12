#pragma once
// The VIP's objective marker (quest 32_2, "ServingVIP"). The objective marks the VIP from
// GlobalEventSubsystem.OnVIPSpawnedOnMap, which a client's game never raises: its VIP is a replica of the
// host's. So the host names its VIP's customer id, and a client hands that replica to the objective's own
// VIPSpawned, which makes the marker as on the host; finishing the objective takes it away. Game thread only.
#include "core/sync/StorySync.h"
#include "game/engine/CachedObject.h"
#include "game/quests/Quests.h"

namespace gsscoop::game
{

class CustomerShare;

class VipMarker
{
  public:
    explicit VipMarker(CustomerShare& customers) : m_customers(customers) {}

    // host: the customer id of UVIPSubsystem.CurrentVIP, k_no_entity for none
    core::NetId host_vip(double now);
    // client: marks the host's VIP on any running objective that waits for one
    void follow(core::NetId vip, double now);
    void reset();

  private:
    CustomerShare& m_customers;
    Quests m_quests;
    SingletonCache m_singletons;
    core::VipMarkLog m_log;
};

} // namespace gsscoop::game
