#include "TruckParts.h"

#include "core/protocol/Protocol.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/shop/WarehouseShare.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

UObject* child_actor(UObject* truck, const wchar_t* component)
{
    return field_object(field_object(truck, component), STR("ChildActor"));
}

bool change_item(UObject* inventory, const std::string& item, std::int32_t diff)
{
    if (diff == 0)
    {
        return true;
    }
    FunctionCall call(inventory, diff > 0 ? STR("AddSoftItem") : STR("RemoveSoftItem"));
    return call.set<RawSoftPtr>("ItemSoftClass", soft_ptr(widen(item))) &&
           call.set<std::int32_t>("Quantity", diff > 0 ? diff : -diff) &&
           (diff < 0 || call.set<bool>("IgnoreLimit", true)) && call.invoke();
}

std::int32_t amount_in(const core::StockCounts& counts, const std::string& item)
{
    const auto it = counts.find(item);
    return it == counts.end() ? 0 : it->second;
}

} // namespace

bool is_products_truck(UObject* actor)
{
    return actor && is_a(actor, L"ProductsTruck_BP_C");
}

TruckParts truck_parts(UObject* truck)
{
    TruckParts parts;
    if (!truck)
    {
        return parts;
    }
    parts.truck = truck;
    parts.crate = child_actor(truck, STR("SupBox"));
    parts.doors[0] = child_actor(truck, STR("TruckDoor_L_BP"));
    parts.doors[1] = child_actor(truck, STR("TruckDoor_R_BP"));
    parts.cargo = field_object(truck, STR("ItemInventory"));
    return parts;
}

std::optional<bool> door_open(UObject* door)
{
    const auto* open = door ? door->GetValuePtrByPropertyNameInChain<bool>(STR("bOpen")) : nullptr;
    return open ? std::optional<bool>(*open) : std::nullopt;
}

std::uint8_t open_doors(const TruckParts& parts)
{
    std::uint8_t flags = 0;
    if (door_open(parts.doors[0]).value_or(false))
    {
        flags |= core::k_truck_door_left;
    }
    if (door_open(parts.doors[1]).value_or(false))
    {
        flags |= core::k_truck_door_right;
    }
    return flags;
}

bool toggle_door(UObject* door)
{
    return door && FunctionCall(door, STR("OpenDoorR")).invoke();
}

bool set_interact_mode(UObject* truck, bool enable)
{
    FunctionCall call(truck, STR("VehicleInteractMode"));
    return call.set<bool>("bEnable", enable) && call.invoke();
}

std::optional<bool> interact_mode(UObject* truck)
{
    FunctionCall mode(truck, STR("GetVehicleInteractMode"));
    return mode.invoke() ? mode.get<bool>("ReturnValue") : std::nullopt;
}

void refresh_crate(const TruckParts& parts)
{
    if (!parts.crate || !parts.cargo)
    {
        return;
    }
    FunctionCall change(parts.crate, STR("ChangeInventory"));
    if (change.set<UObject*>("Inventory", parts.cargo))
    {
        change.invoke();
    }
    FunctionCall(parts.crate, STR("UpdateItemBox")).invoke();
}

core::StockCounts read_counts(UObject* inventory)
{
    return inventory_counts(inventory);
}

bool add_counts(UObject* inventory, const core::StockCounts& counts)
{
    bool ok = inventory != nullptr;
    for (const auto& [item, amount] : counts)
    {
        ok = (amount <= 0 || (inventory && change_item(inventory, item, amount))) && ok;
    }
    return ok;
}

bool remove_counts(UObject* inventory, const core::StockCounts& counts)
{
    bool ok = inventory != nullptr;
    for (const auto& [item, amount] : counts)
    {
        ok = (amount <= 0 || (inventory && change_item(inventory, item, -amount))) && ok;
    }
    return ok;
}

bool set_counts(UObject* inventory, const core::StockCounts& counts)
{
    if (!inventory)
    {
        return false;
    }
    const core::StockCounts have = read_counts(inventory);
    bool ok = true;
    for (const auto& [item, amount] : have)
    {
        ok = change_item(inventory, item, amount_in(counts, item) - amount) && ok;
    }
    for (const auto& [item, amount] : counts)
    {
        if (!have.contains(item))
        {
            ok = change_item(inventory, item, amount) && ok;
        }
    }
    return ok && read_counts(inventory) == counts;
}

UObject* find_warehouse()
{
    std::vector<UObject*> racks;
    UObjectGlobals::FindAllOf(STR("MagazineShelf_C"), racks);
    for (UObject* rack : racks)
    {
        if (rack && !rack->HasAnyFlags(RF_ClassDefaultObject))
        {
            if (UObject* inv = field_object(rack, STR("Inventory")))
            {
                return inv;
            }
        }
    }
    return nullptr;
}

UObject* pending_order(UObject* game_state)
{
    return field_object(game_state, STR("ProductsInventory"));
}

UObject* held_actor(UObject* pawn)
{
    return pawn ? actor_field(pawn, STR("HandleActor")) : nullptr;
}

std::string describe(const core::StockCounts& counts)
{
    std::string out;
    for (const auto& [item, amount] : counts)
    {
        out += std::format("{}{} {}", out.empty() ? "" : ", ", amount, short_class_name(item));
    }
    return out.empty() ? std::string("nothing") : out;
}

} // namespace gsscoop::game
