#pragma once
// The quest, story, challenge, unlock and key item systems, as one member of SyncSystems. Made in this order.
#include "ChallengeShare.h"
#include "game/customers/CustomerShare.h"
#include "game/Notices.h"
#include "game/story/StoryShare.h"
#include "game/SyncSystem.h"
#include "KeyBuyShare.h"
#include "KeyPickupShare.h"
#include "QuestShare.h"
#include "UnlockShare.h"

#include <utility>
#include <vector>

namespace gsscoop::game
{

struct QuestSystems
{
    // replay: for QuestShare
    QuestSystems(std::vector<SyncSystem*> replay, CustomerShare& customers, Notices& notices)
        : quests{std::move(replay)}, story{customers}, key_pickups{notices}, key_buys{notices}
    {
    }

    QuestShare quests;
    StoryShare story;
    ChallengeShare challenges;
    UnlockShare unlocks;
    KeyPickupShare key_pickups;
    KeyBuyShare key_buys;
};

} // namespace gsscoop::game
