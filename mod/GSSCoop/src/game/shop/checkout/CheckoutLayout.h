#pragma once
// The register (ACashShop), pump and customer fields the checkout reads and writes in place.
// Game thread only.
#include "game/engine/Prop.h"

#include <cstdint>

namespace gsscoop::game::cash
{

using ObjectProp = Prop<RC::Unreal::UObject*>;

// TArray<FCashShopProduct>: UClass* ProductClass, int32 ItemAmount, int32 ItemsScannedSuccessfully.
extern const ArrayLayout k_products_to_scan;
extern const ArrayLayout k_products_on_belt;
extern const ArrayLayout k_products_scanned;
extern const Prop<RawArray> k_products_in_bag;
extern const ArrayLayout k_spawned_actors;
extern const Prop<bool> k_minigame_active;
extern const Prop<bool> k_timer_started;
extern const Prop<bool> k_customer_waiting;
extern const Prop<std::int32_t> k_minigame_products;
extern const Prop<std::int32_t> k_minigame_scanned;
extern const Prop<std::int32_t> k_minigame_failed;
extern const ObjectProp k_cash_basket;
extern const ObjectProp k_started_character;
// AInteractableActor.Waypoints: TArray<FWayPoint>, the queued AAICharacterBase first.
extern const ArrayLayout k_waypoints;

extern const ObjectProp k_current_task;  // AAICharacterBase
extern const ObjectProp k_target_actor;  // AAICharacterBase
extern const ObjectProp k_task_customer; // UTaskBase.AICharacterBase
extern const ObjectProp k_owner_character;
extern const ObjectProp k_item_inventory;

// What a client's checkout of a host customer at its register needs.
extern const LayoutTable k_register_layout;
// The same at a pump.
extern const LayoutTable k_pump_layout;

} // namespace gsscoop::game::cash
