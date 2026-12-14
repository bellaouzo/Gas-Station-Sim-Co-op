#pragma once
// The placed collectible cards picked up in this world: CollectibleItemsManager.RemovedCards on the game
// state, which the game saves (docs/systems/collectibles.md). Read and written in place. Game thread only.
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// Null while there is no game state.
RC::Unreal::UObject* card_manager();
// Each entry as an object path, like
// "/Game/Maps/Demo_map_Environment.Demo_map_Environment:PersistentLevel.CollectibleCard_BP_Child007_2".
std::vector<std::string> removed_cards(RC::Unreal::UObject* manager);
// Appends one, as the card's own pickup does. False if the array can't be written.
bool add_removed(RC::Unreal::UObject* manager, const std::string& card);

} // namespace gsscoop::game
