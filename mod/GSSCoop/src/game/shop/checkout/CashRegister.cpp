#include "CashRegister.h"

#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/shop/WarehouseShare.h"

#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <format>

namespace gsscoop::game::cash
{

using namespace RC::Unreal;

namespace
{

constexpr const wchar_t* k_basket_arrays[] = {STR("ProductsToScan"), STR("ProductsOnBelt"), STR("ProductsAlreadyScanned")};
constexpr const wchar_t* k_basket_counters[] = {STR("CurrentMinigameProducts"), STR("CurrentMinigameScannedProducts"),
                                                STR("CurrentMinigameFailedProducts")};

} // namespace

const char* result_text(std::uint8_t result)
{
    return result == 0 ? "success" : result == 1 ? "failed" : "ignored";
}

std::vector<std::pair<core::NetId, UObject*>> registers(const EntityRegistry& entities)
{
    static UClass* cls = nullptr;  // a native class, so it never unloads
    if (!cls)
    {
        cls = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, STR("/Script/GSS2.CashShop"));
    }
    std::vector<std::pair<core::NetId, UObject*>> out;
    for (const core::NetId id : entities.ids())
    {
        UObject* obj = entities.actor(id);
        if (obj && cls && obj->IsA(cls))
        {
            out.emplace_back(id, obj);
        }
    }
    return out;
}

void set_object(UObject* obj, const wchar_t* field, UObject* value)
{
    if (auto** p = obj ? obj->GetValuePtrByPropertyNameInChain<UObject*>(field) : nullptr)
    {
        *p = value;
    }
}

void set_waiting(UObject* station, bool waiting)
{
    FunctionCall call(station, STR("SetCustomerWaitingToBeServed"));
    if (call.set<bool>("bNewValue", waiting))
    {
        call.invoke();
    }
}


void set_int(UObject* obj, const wchar_t* field, std::int32_t value)
{
    if (auto* p = obj->GetValuePtrByPropertyNameInChain<std::int32_t>(field))
    {
        *p = value;
    }
}

void clear_basket(UObject* station)
{
    for (const auto* field : k_basket_arrays)
    {
        if (auto* a = station->GetValuePtrByPropertyNameInChain<RawArray>(field))
        {
            a->num = 0;
        }
    }
    for (const auto* field : k_basket_counters)
    {
        set_int(station, field, 0);
    }
}

bool minigame_active(UObject* station)
{
    const auto* busy = station ? station->GetValuePtrByPropertyNameInChain<bool>(STR("bMinigameActive")) : nullptr;
    return busy && *busy;
}

UObject* current_user(UObject* station)
{
    FunctionCall user(station, STR("GetCurrentUser"));
    return user.invoke() ? user.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
}

std::int32_t array_size(UObject* obj, const wchar_t* field)
{
    const auto* a = obj ? obj->GetValuePtrByPropertyNameInChain<RawArray>(field) : nullptr;
    return a ? a->num : -1;
}

std::int32_t int_field(UObject* obj, const wchar_t* field)
{
    const auto* v = obj ? obj->GetValuePtrByPropertyNameInChain<std::int32_t>(field) : nullptr;
    return v ? *v : -1;
}

std::int32_t carried(UObject* pawn)
{
    std::int32_t total = 0;
    for (const auto& [item, amount] : inventory_counts(field_object(pawn, STR("ItemInventory"))))
    {
        total += amount;
    }
    return total;
}

std::string register_state(UObject* station, UObject* replica)
{
    const auto* active = station->GetValuePtrByPropertyNameInChain<bool>(STR("bMinigameActive"));
    UObject* started = field_object(station, STR("StartedMiniGameCharacter"));
    return std::format("to scan {}, on belt {}, scanned {}, in bag {}, belt actors {}, basket box {}, counters {}/{}/{}, "
                       "minigame {}, started with {}, replica carries {}",
                       array_size(station, STR("ProductsToScan")), array_size(station, STR("ProductsOnBelt")),
                       array_size(station, STR("ProductsAlreadyScanned")), array_size(station, STR("ProductsInBag")),
                       array_size(station, STR("SpawnedActors")),
                       carried(field_object(station, STR("CashBasket"))),
                       int_field(station, STR("CurrentMinigameProducts")),
                       int_field(station, STR("CurrentMinigameScannedProducts")),
                       int_field(station, STR("CurrentMinigameFailedProducts")), active && *active ? "on" : "off",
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
    const auto* products = station->GetValuePtrByPropertyNameInChain<RawArray>(STR("ProductsToScan"));
    for (std::int32_t i = 0; products && products->data && i < products->num; ++i)
    {
        const std::uint8_t* entry = products->data + static_cast<std::size_t>(i) * k_product_size;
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
    for (const auto& [item, amount] : inventory_counts(field_object(pawn, STR("ItemInventory"))))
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
