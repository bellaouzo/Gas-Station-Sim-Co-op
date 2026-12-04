#include "FuelTank.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/LocalPlayer.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "fuel";
constexpr double k_search_interval = 2.0;

bool live(UObject* obj)
{
    return obj && !obj->IsUnreachable() && !obj->HasAnyInternalFlags(EInternalObjectFlags::PendingKill) &&
           !obj->HasAnyFlags(RF_ClassDefaultObject);
}

} // namespace

// The fuel minigame drains, and the tanker pours into, GSSCharacterBase.ItemInventory of the local
// player's character (bytecode), so that is the one to read.
UObject* FuelTank::inventory(double now)
{
    if (UObject* cached = m_inventory.Get(); live(cached))
    {
        return cached;
    }
    if (now < m_next_search)
    {
        return nullptr;
    }
    m_next_search = now + k_search_interval;
    UObject* pc = find_local_controller();
    UObject* pawn = field_object(pc, STR("Pawn"));
    UObject* inv = field_object(pawn, STR("ItemInventory"));
    if (!live(pawn) || !live(inv))
    {
        return nullptr;
    }
    m_inventory = FWeakObjectPtr(inv);
    m_changed = true;
    if (!std::exchange(m_logged, true))
    {
        log_info(k_system, "reading the fuel tank on " + narrow(pawn->GetFullName()));
    }
    return inv;
}

std::optional<FuelTank::Reading> FuelTank::read(double now)
{
    UObject* inv = inventory(now);
    const auto* level = inv ? inv->GetValuePtrByPropertyNameInChain<float>(STR("CurrentFuelCapacity")) : nullptr;
    const auto* capacity = inv ? inv->GetValuePtrByPropertyNameInChain<float>(STR("MaxFuelCapacity")) : nullptr;
    if (!level || !capacity)
    {
        if (inv && !std::exchange(m_read_warned, true))
        {
            log_error(k_system, "the inventory has no CurrentFuelCapacity or MaxFuelCapacity; the tank is not shared");
        }
        return std::nullopt;
    }
    return Reading{*level, *capacity};
}

bool FuelTank::add(float litres, double now)
{
    FunctionCall call(inventory(now), STR("AddFuel"));
    if (!call.valid() || !call.set<float>("Amount", litres))
    {
        if (call.valid() && !std::exchange(m_write_warned, true))
        {
            log_error(k_system, "InventoryComponent:AddFuel has other parameters; can't apply the shared tank");
        }
        return false;
    }
    return call.invoke();
}

bool FuelTank::set_capacity(float capacity, double now)
{
    UObject* inv = inventory(now);
    auto* field = inv ? inv->GetValuePtrByPropertyNameInChain<float>(STR("MaxFuelCapacity")) : nullptr;
    if (!field)
    {
        return false;
    }
    *field = capacity;
    return true;
}

bool FuelTank::take_changed()
{
    return std::exchange(m_changed, false);
}

void FuelTank::forget()
{
    m_inventory = FWeakObjectPtr();
    m_next_search = 0.0;
    m_changed = false;
}

} // namespace gsscoop::game
