#pragma once
// The worker systems, as one member of SyncSystems. Made in this order.
#include "game/Notices.h"
#include "game/PlayerActions.h"
#include "WorkerFreeze.h"
#include "WorkerPlans.h"
#include "WorkerShare.h"
#include "WorkerStats.h"

namespace gsscoop::game
{

struct WorkerSystems
{
    WorkerSystems(PlayerActions& actions, Notices& notices) : stats{share}, plans{actions, share, notices} {}

    WorkerFreeze freeze;
    WorkerShare share;
    WorkerStats stats;
    WorkerPlans plans;
};

} // namespace gsscoop::game
