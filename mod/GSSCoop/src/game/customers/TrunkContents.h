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
// Into a player's CollectiblesItemsInventory; returns how many card classes went in.
std::size_t give_cards(RC::Unreal::UObject* collection, const std::vector<core::TrunkItem>& cards,
                       ReplicaSpawner& classes);
// The loot panel the trunk's open put on this screen.
void close_loot_panel(RC::Unreal::UObject* trunk);

} // namespace gsscoop::game
