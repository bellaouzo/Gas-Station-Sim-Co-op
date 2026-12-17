#include "DeliveryQueue.h"

#include "ComingVehicles.h"
#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"

#include <format>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// AGSSGameState
const Prop<bool> k_spawn_blocked{L"bSpawnNewVehiclesIsBlocked"};
const ArrayLayout k_vehicles{L"Vehicles", sizeof(UObject*)};

bool any_live(const std::wstring& name)
{
    std::vector<UObject*> found;
    find_all_of(name.c_str(), found);
    for (UObject* obj : found)
    {
        if (live_actor(obj))
        {
            return true;
        }
    }
    return false;
}

} // namespace

DeliveryQueue::DeliveryQueue(const char* system, const char* class_path, const char* what)
    : m_system(system), m_path(class_path), m_what(what)
{
    const auto dot = m_path.rfind('.');
    m_name = widen(dot == std::string::npos ? m_path : m_path.substr(dot + 1));
}

void DeliveryQueue::clear()
{
    m_call.clear();
    m_told_road = false;
    m_told_live = false;
    m_spawn_blocked = false;
}

// GSSGameState.Vehicles is the live list the PC's delivery status walks to find the truck.
core::VehicleCall::Seen DeliveryQueue::seen(UObject* game_state)
{
    core::VehicleCall::Seen out;
    const RawArray* queue = coming_vehicles(field_object(game_state, STR("AIManager")));
    out.queued = queue && find_coming(*queue, m_name) >= 0;
    m_spawn_blocked = k_spawn_blocked.get(game_state).value_or(false);
    const RawArray* vehicles = k_vehicles.array(game_state);
    if (!sane_array(vehicles))
    {
        if (!m_told_road)
        {
            m_told_road = true;
            log_warn(m_system, "GSSGameState.Vehicles can't be read; a delivery vehicle on the road goes unseen");
        }
        return out;
    }
    for (std::int32_t i = 0; i < vehicles->num && !out.on_road; ++i)
    {
        UObject* actor = *reinterpret_cast<UObject**>(k_vehicles.entry(*vehicles, i));
        out.on_road = live_actor(actor) && is_a(actor, m_name.c_str());
    }
    return out;
}

void DeliveryQueue::tick(UObject* game_state, double now)
{
    if (!game_state)
    {
        return;
    }
    const auto queued_at = m_call.queued_at();
    const auto step = m_call.update(seen(game_state), now);
    if (step == core::VehicleCall::Step::None)
    {
        return;
    }
    const std::string name = narrow(m_name);
    switch (step)
    {
    case core::VehicleCall::Step::Queue:
        queue(game_state, now);
        break;
    case core::VehicleCall::Step::AlreadyQueued:
        log_info(m_system, std::format("a {} is already in the game's queue (ComingVehicles: {}); it takes the "
                                       "client's order along",
                                       m_what, coming_vehicles_text(field_object(game_state, STR("AIManager")))));
        break;
    case core::VehicleCall::Step::WaitForRoad:
        log_info(m_system, std::format("a {} is still on the road; the next one is queued once it is gone", m_what));
        break;
    case core::VehicleCall::Step::Spawned:
        log_info(m_system, queued_at ? std::format("{} {} is on its way, {:.1f} s after this mod queued it", m_what,
                                                   name, now - *queued_at)
                                     : std::format("{} {} is on its way", m_what, name));
        break;
    case core::VehicleCall::Step::Lost:
        if (any_live(m_name))
        {
            log_info(m_system,
                     std::format("{} {} is on its way, though GSSGameState.Vehicles doesn't list it", m_what, name));
            break;
        }
        log_warn(m_system, std::format("{} left ComingVehicles {:.0f} s after this mod queued it, but none spawned; "
                                       "the queue didn't work",
                                       name, queued_at ? now - *queued_at : 0.0));
        break;
    case core::VehicleCall::Step::None:
        break;
    }
}

void DeliveryQueue::queue(UObject* game_state, double now)
{
    UObject* ai_manager = field_object(game_state, STR("AIManager"));
    RawArray* queue = coming_vehicles(ai_manager);
    if (!queue)
    {
        m_call.failed(now);
        log_warn(m_system, std::format("can't queue a {}: AIManager.ComingVehicles not found", m_what));
        return;
    }
    // Vehicles may not list every truck; a second one at once must not come.
    if (any_live(m_name))
    {
        m_call.failed(now);
        if (!m_told_live)
        {
            m_told_live = true;
            log_info(m_system, std::format("a {} exists already, though GSSGameState.Vehicles doesn't list it; "
                                           "queued later if the goods still wait",
                                           m_what));
        }
        return;
    }
    UClass* cls = m_loader.load_class(m_path);
    const std::string before = coming_vehicles_text(ai_manager);
    if (!cls || !append_coming(*queue, cls))
    {
        m_call.failed(now);
        log_error(m_system, std::format("can't queue a {} ({}); ComingVehicles stays {}", m_what,
                                        cls ? "no memory" : "class not loaded", before));
        return;
    }
    m_call.queued(now);
    m_told_live = false;
    log_info(m_system, std::format("queued a {} for the client's order: ComingVehicles was {}, now {}", m_what, before,
                                   coming_vehicles_text(ai_manager)));
}

void DeliveryQueue::cancel(UObject* game_state)
{
    if (!m_call.cancel())
    {
        return;
    }
    UObject* ai_manager = field_object(game_state, STR("AIManager"));
    RawArray* queue = coming_vehicles(ai_manager);
    const std::int32_t at = queue ? find_coming(*queue, m_name) : -1;
    if (at < 0)
    {
        return;
    }
    const std::string before = coming_vehicles_text(ai_manager);
    remove_coming(*queue, at);
    log_info(m_system, std::format("nothing left for the queued {}; taken out of ComingVehicles (was {}, now {})",
                                   m_what, before, coming_vehicles_text(ai_manager)));
}

std::string DeliveryQueue::status(double now) const
{
    if (const auto since = m_call.in_queue_since())
    {
        return std::format("the {} has waited in ComingVehicles for {:.0f} s and the game hasn't sent it{}", m_what,
                           now - *since, m_spawn_blocked ? " (GSSGameState.bSpawnNewVehiclesIsBlocked is set)" : "");
    }
    if (const auto at = m_call.queued_at())
    {
        return std::format("the {} this mod queued {:.0f} s ago left ComingVehicles but isn't on the road", m_what,
                           now - *at);
    }
    if (m_call.wanted())
    {
        return std::format("a {} was still on the road or couldn't be queued", m_what);
    }
    return std::format("no {} took it", m_what);
}

} // namespace gsscoop::game
