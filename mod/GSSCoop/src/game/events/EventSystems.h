#pragma once
// The random event systems, as one member of SyncSystems. Made in this order.
#include "DennisShare.h"
#include "ElvisShare.h"
#include "EventShare.h"
#include "game/customers/CustomerShare.h"
#include "game/PlayerActions.h"
#include "game/players/PuppetManager.h"
#include "ThiefShare.h"

namespace gsscoop::game
{

struct EventSystems
{
    EventSystems(PlayerActions& actions, CustomerShare& customers, const PuppetManager& puppets)
        : dennis{actions, customers, puppets}
    {
    }

    EventShare events;
    DennisShare dennis;
    ElvisShare elvis;
    ThiefShare thief;
};

} // namespace gsscoop::game
