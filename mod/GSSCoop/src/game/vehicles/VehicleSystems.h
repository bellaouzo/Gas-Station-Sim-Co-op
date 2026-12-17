#pragma once
// The systems for the players' own vehicles, as one member of SyncSystems. Made in this order.
#include "DuneShare.h"
#include "game/Notices.h"
#include "game/PlayerActions.h"
#include "game/players/PuppetManager.h"
#include "game/shop/StationLocks.h"
#include "RideShare.h"
#include "VehicleFuelShare.h"
#include "VehicleShare.h"

namespace gsscoop::game
{

struct VehicleSystems
{
    VehicleSystems(const StationLocks& locks, PuppetManager& puppets, PlayerActions& actions, Notices& notices)
        : vehicles{locks, puppets}, rides{actions, vehicles, puppets, notices}
    {
    }

    VehicleShare vehicles;
    DuneShare dunes;
    VehicleFuelShare fuel;
    RideShare rides;
};

} // namespace gsscoop::game
