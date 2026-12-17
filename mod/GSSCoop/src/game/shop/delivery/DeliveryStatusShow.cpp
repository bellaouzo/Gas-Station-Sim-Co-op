#include "DeliveryStatusShow.h"

#include "ComingVehicles.h"
#include "game/engine/Log.h"

#include <format>
#include <iterator>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "delivery";

struct KindDef
{
    const char* path;
    bool sweep;
};

// The client's own painting order leaves its truck in this queue; PaintingOrders takes that one out and
// has the host order the real truck, so it isn't swept here. A garbage order is free and asks the host
// either way, so the client's own garbage truck is swept like the others.
constexpr KindDef k_defs[] = {
    {"/Game/Blueprints/Vehicles/ProductsTruck_BP.ProductsTruck_BP_C", true},
    {"/Game/Blueprints/Vehicles/OilTruck_BP.OilTruck_BP_C", true},
    {"/Game/DLC001_Customization/Blueprints/RepaintService/RepaintTruck_BP.RepaintTruck_BP_C", false},
    {"/Game/Blueprints/Vehicles/TrashTruck_BP.TrashTruck_BP_C", true},
};
static_assert(std::size(k_defs) == core::k_delivery_vehicles.size());

} // namespace

DeliveryStatusShow::DeliveryStatusShow()
{
    for (std::size_t i = 0; i < m_kinds.size(); ++i)
    {
        Kind& k = m_kinds[i];
        k.bit = core::k_delivery_vehicles[i].bit;
        k.path = k_defs[i].path;
        k.sweep = k_defs[i].sweep;
        k.name = widen(core::k_delivery_vehicles[i].vehicle_class);
        k.what = core::k_delivery_vehicles[i].what;
    }
}

RawArray* DeliveryStatusShow::queue(UObject* game_state)
{
    UObject* ai_manager = game_state ? field_object(game_state, STR("AIManager")) : nullptr;
    if (ai_manager != m_ai_manager.Get())
    {
        // A new map has its own AIManager; the old entries went with the old one.
        m_ai_manager = FWeakObjectPtr(ai_manager);
        for (Kind& k : m_kinds)
        {
            k.shown = false;
            k.taken = false;
        }
    }
    RawArray* arr = coming_vehicles(ai_manager);
    if (!arr && ai_manager && !m_told_unreadable)
    {
        m_told_unreadable = true;
        log_warn(k_system, "AIManager.ComingVehicles can't be read; the PC delivery status won't show the host's "
                           "deliveries");
    }
    return arr;
}

void DeliveryStatusShow::apply(UObject* game_state, std::uint8_t kinds)
{
    RawArray* arr = queue(game_state);
    if (!arr)
    {
        return;
    }
    for (Kind& k : m_kinds)
    {
        apply_kind(k, *arr, (kinds & k.bit) != 0);
    }
}

void DeliveryStatusShow::apply_kind(Kind& k, RawArray& arr, bool want)
{
    if (k.shown && find_coming(arr, k.name) < 0)
    {
        k.shown = false;
        if (want)
        {
            k.taken = true;
            log_warn(k_system, std::format("PC delivery status: something took the {} out of ComingVehicles; not "
                                           "put back while the host's {} is coming",
                                           narrow(k.name), k.what));
        }
    }
    remove_stale(k, arr);
    if (!want)
    {
        k.taken = false;
        if (k.shown)
        {
            remove_coming(arr, find_coming(arr, k.name));
            k.shown = false;
            log_info(k_system, std::format("PC delivery status: the host's {} is no longer coming", k.what));
        }
        return;
    }
    if (k.shown || k.taken)
    {
        return;
    }
    UClass* cls = m_loader.load_class(k.path);
    if (!cls || !append_coming(arr, cls))
    {
        k.taken = true;
        log_warn(k_system, std::format("PC delivery status: can't show the host's {} ({})", k.what,
                                       cls ? "no memory" : "class not loaded"));
        return;
    }
    k.shown = true;
    log_info(k_system, std::format("PC delivery status: showing the host's {}", k.what));
}

// The replica truck's own graph and this game's own order may add the class too.
void DeliveryStatusShow::remove_stale(Kind& k, RawArray& arr)
{
    if (!k.sweep)
    {
        return;
    }
    const std::int32_t keep = k.shown ? 1 : 0;
    std::int32_t removed = 0;
    for (std::int32_t n = count_coming(arr, k.name); n > keep; --n)
    {
        remove_coming(arr, find_coming(arr, k.name));
        ++removed;
    }
    if (removed > 0)
    {
        log_info(k_system, std::format("PC delivery status: took {} stale {} out of ComingVehicles; nothing on a "
                                       "client sends it",
                                       removed, narrow(k.name)));
    }
}

void DeliveryStatusShow::clear(UObject* game_state)
{
    RawArray* arr = queue(game_state);
    for (Kind& k : m_kinds)
    {
        if (arr && k.shown)
        {
            remove_coming(*arr, find_coming(*arr, k.name));
            log_info(k_system, std::format("PC delivery status: the host's {} taken out of ComingVehicles; the "
                                           "session ended",
                                           k.what));
        }
        k.shown = false;
        k.taken = false;
        if (arr)
        {
            remove_stale(k, *arr);
        }
    }
    m_told_unreadable = false;
}

bool DeliveryStatusShow::showing(std::uint8_t bit) const
{
    for (const Kind& k : m_kinds)
    {
        if (k.bit == bit)
        {
            return k.shown;
        }
    }
    return false;
}

std::uint8_t queued_kinds(UObject* game_state)
{
    const RawArray* arr = coming_vehicles(game_state ? field_object(game_state, STR("AIManager")) : nullptr);
    std::uint8_t out = 0;
    if (!arr || arr->num == 0)
    {
        return out;
    }
    for (const auto& v : core::k_delivery_vehicles)
    {
        if (find_coming(*arr, widen(v.vehicle_class)) >= 0)
        {
            out |= v.bit;
        }
    }
    return out;
}

} // namespace gsscoop::game
