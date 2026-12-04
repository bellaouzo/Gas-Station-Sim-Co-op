#pragma once
// The parts of a products truck the delivery sync reads and drives, and the inventories goods move
// between (docs/systems/orders.md). Game thread only.
#include "core/sync/StockSync.h"

#include <cstdint>
#include <optional>
#include <string>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

struct TruckParts
{
    RC::Unreal::UObject* truck{};
    RC::Unreal::UObject* crate{};    // SupBox_BP_C, which spawns the pallet
    RC::Unreal::UObject* doors[2]{}; // left, right
    RC::Unreal::UObject* cargo{};    // the truck's ItemInventory, shown by the crate
};

bool is_products_truck(RC::Unreal::UObject* actor);
TruckParts truck_parts(RC::Unreal::UObject* truck);
// k_truck_door_left / k_truck_door_right for the doors that are open
std::uint8_t open_doors(const TruckParts& parts);
std::optional<bool> door_open(RC::Unreal::UObject* door);
// Opens a closed door and closes an open one, with the game's animation.
bool toggle_door(RC::Unreal::UObject* door);
bool set_interact_mode(RC::Unreal::UObject* truck, bool enable);
// What VehicleInteractMode last set (GetVehicleInteractMode; saved with the vehicle), for a truck that
// parked before this session hooked the call. Nullopt if the getter can't be called.
std::optional<bool> interact_mode(RC::Unreal::UObject* truck);
// Redraws the crate from the truck's inventory.
void refresh_crate(const TruckParts& parts);

// Item class path to quantity over the inventory's slots.
core::StockCounts read_counts(RC::Unreal::UObject* inventory);
// Each false return means some item could not be changed.
bool add_counts(RC::Unreal::UObject* inventory, const core::StockCounts& counts);
bool remove_counts(RC::Unreal::UObject* inventory, const core::StockCounts& counts);
bool set_counts(RC::Unreal::UObject* inventory, const core::StockCounts& counts);

// The warehouse inventory, found through a rack that shows it. A full object search: call it rarely.
RC::Unreal::UObject* find_warehouse();
// AGSSGameState.ProductsInventory, where an order waits for its truck.
RC::Unreal::UObject* pending_order(RC::Unreal::UObject* game_state);
// What a character holds (GSSCharacterBase.HandleActor).
RC::Unreal::UObject* held_actor(RC::Unreal::UObject* pawn);

// "24 Soda_C, 12 Chips_C" for logs.
std::string describe(const core::StockCounts& counts);

} // namespace gsscoop::game
