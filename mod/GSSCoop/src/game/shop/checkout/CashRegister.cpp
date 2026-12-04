#include "CashRegister.h"

#include "CheckoutLayout.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/shop/WarehouseShare.h"
#include "StationQueue.h"

#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game::cash
{

using namespace RC::Unreal;

namespace
{

const ArrayLayout* const k_basket_arrays[] = {&k_products_to_scan, &k_products_on_belt, &k_products_scanned};
const Prop<std::int32_t>* const k_basket_counters[] = {&k_minigame_products, &k_minigame_scanned, &k_minigame_failed};

} // namespace

const char* result_text(std::uint8_t result)
{
    return result == 0 ? "success" : result == 1 ? "failed" : "ignored";
}

std::vector<std::pair<core::NetId, UObject*>> registers(const EntityRegistry& entities)
{
    return stations_of(entities, STR("/Script/GSS2.CashShop"));
}

void set_waiting(UObject* station, bool waiting)
{
    FunctionCall call(station, STR("SetCustomerWaitingToBeServed"));
    if (call.set<bool>("bNewValue", waiting))
    {
        call.invoke();
    }
}

void clear_basket(UObject* station)
{
    for (const ArrayLayout* field : k_basket_arrays)
    {
        if (RawArray* a = field->array(station))
        {
            a->num = 0;
        }
    }
    for (const auto* field : k_basket_counters)
    {
        field->set(station, 0);
    }
}

bool minigame_active(UObject* station)
{
    return k_minigame_active.get(station).value_or(false);
}

UObject* current_user(UObject* station)
{
    FunctionCall user(station, STR("GetCurrentUser"));
    return user.invoke() ? user.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

std::int32_t array_size(UObject* obj, const PropBase& array)
{
    const auto* a = static_cast<const RawArray*>(array.address(obj));
    return a ? a->num : -1;
}

std::int32_t carried(UObject* pawn)
{
    std::int32_t total = 0;
    for (const auto& [item, amount] : inventory_counts(k_item_inventory.object(pawn)))
    {
        total += amount;
    }
    return total;
}

std::string register_state(UObject* station, UObject* replica)
{
    UObject* started = k_started_character.object(station);
    return std::format(
        "to scan {}, on belt {}, scanned {}, in bag {}, belt actors {}, basket box {}, counters {}/{}/{}, "
        "minigame {}, started with {}, replica carries {}",
        array_size(station, k_products_to_scan), array_size(station, k_products_on_belt),
        array_size(station, k_products_scanned), array_size(station, k_products_in_bag),
        array_size(station, k_spawned_actors), carried(k_cash_basket.object(station)),
        k_minigame_products.get(station).value_or(-1), k_minigame_scanned.get(station).value_or(-1),
        k_minigame_failed.get(station).value_or(-1), minigame_active(station) ? "on" : "off",
        started ? narrow(started->GetName()) : "none", replica ? carried(replica) : -1);
}

bool call_with_actor(UObject* self, const wchar_t* function, const char* param, UObject* actor)
{
    FunctionCall call(self, function);
    return call.set<UObject*>(param, actor) && call.invoke();
}

std::string class_name(UObject* obj)
{
    auto* cls = obj ? obj->GetClassPrivate() : nullptr;
    return cls ? narrow(cls->GetName()) : std::string{};
}

std::vector<core::BasketItem> register_lines(UObject* station)
{
    std::vector<core::BasketItem> items;
    const RawArray* products = k_products_to_scan.array(station);
    for (std::int32_t i = 0; products && products->data && i < products->num; ++i)
    {
        const std::uint8_t* entry = k_products_to_scan.entry(*products, i);
        auto* cls = *reinterpret_cast<UClass* const*>(entry);
        const auto amount = *reinterpret_cast<const std::int32_t*>(entry + 0x8);
        if (cls && amount > 0)
        {
            items.push_back({narrow(cls->GetPathName()), amount});
        }
    }
    return items;
}

std::vector<core::BasketItem> inventory_lines(UObject* pawn)
{
    std::vector<core::BasketItem> items;
    for (const auto& [item, amount] : inventory_counts(k_item_inventory.object(pawn)))
    {
        items.push_back({item, amount});
    }
    return items;
}

std::string describe(const std::vector<core::BasketItem>& items)
{
    std::string out;
    std::int32_t total = 0;
    for (const auto& item : items)
    {
        out += std::format("{}{} x{}", out.empty() ? "" : ", ", short_class_name(item.item_class), item.amount);
        total += item.amount;
    }
    return std::format("{} items ({})", total, out.empty() ? "none" : out);
}

} // namespace gsscoop::game::cash
