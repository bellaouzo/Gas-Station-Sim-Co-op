#pragma once
// A customer car's trunk (00_MaskBack_C, the child actor of the car's MaskBack component), read and written
// in place. Game thread only.
#include "core/protocol/TrunkMessages.h"
#include "core/sync/TrunkSync.h"

#include <cstddef>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

class ReplicaSpawner;

// Null if the car has no trunk that can be looted.
RC::Unreal::UObject* trunk_of(RC::Unreal::UObject* car);

core::TrunkLootMsg read_trunk(RC::Unreal::UObject* trunk, core::NetId vehicle);
core::TrunkLock read_lock(RC::Unreal::UObject* trunk);
void write_lock(RC::Unreal::UObject* trunk, const core::TrunkLock& lock);

// Makes the trunk hold what the host's holds. False if its inventory can't be written; a card class that
// can't be loaded is left out.
bool write_trunk(RC::Unreal::UObject* trunk, const core::TrunkLootMsg& state, ReplicaSpawner& classes);
// Takes everything out without giving it to anyone.
void empty_trunk(RC::Unreal::UObject* trunk);
// The game's own opening after a successful lockpick, which gives the loot to the local player.
bool open_trunk(RC::Unreal::UObject* trunk);

// The trunk's cards, taken out so its open gives none.
std::vector<core::TrunkItem> take_cards(RC::Unreal::UObject* trunk);
// What a CollectiblesItemsInventory holds, one entry per card class.
std::vector<core::TrunkItem> card_counts(RC::Unreal::UObject* collection);
// Into a player's CollectiblesItemsInventory; returns how many card classes went in.
std::size_t give_cards(RC::Unreal::UObject* collection, const std::vector<core::TrunkItem>& cards,
                       ReplicaSpawner& classes);
// The loot panel the trunk's open put on this screen.
void close_loot_panel(RC::Unreal::UObject* trunk);

struct FailedPick
{
    bool alarm{};     // the car's alarm went on
    bool sent_home{}; // its customer was sent home for stealing
};

// What the game's OpenMask(false) does to the world, without its failure panel: the trunk's money goes,
// the car's alarm sounds, the car's customer leaves and the lock is zeroed. clear_items first empties the
// items, as the lockpick minigame does before it fails.
FailedPick fail_pick(RC::Unreal::UObject* trunk, bool clear_items);
// What leaving the lockpick minigame early does: CleanInventory on the trunk's items, nothing else.
bool quit_pick(RC::Unreal::UObject* trunk);
// The failure panel OpenMask(false) shows (WBP_LootingFailed), on this screen only.
bool show_failed_panel(ReplicaSpawner& classes);

} // namespace gsscoop::game
