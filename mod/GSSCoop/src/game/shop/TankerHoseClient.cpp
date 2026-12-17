// TankerHose, client side: the host's hose, pour sound, valve marker and notification shown on the replica tanker.
#include "game/customers/CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/ui/hud/SideNotifications.h"
#include "TankerHose.h"

#include <format>
#include <set>
#include <Unreal/UObject.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "fuel";
constexpr float k_max_distance = 1000.f; // cm between the client's target and the host's

float distance_squared(const core::Vec3& a, const core::Vec3& b)
{
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

// This world's copy of the host's target: the nearest actor of its class.
UObject* find_target(const core::HoseState& want)
{
    std::vector<UObject*> found;
    find_all_of(widen(short_class_name(want.target)), found);
    UObject* best = nullptr;
    float best_d = k_max_distance * k_max_distance;
    for (UObject* actor : found)
    {
        if (!live_actor(actor))
        {
            continue;
        }
        if (const float d = distance_squared(actor_location(actor), want.target_pos); d <= best_d)
        {
            best = actor;
            best_d = d;
        }
    }
    return best;
}

} // namespace

bool TankerHose::use_pistol(UObject* tanker, UObject* target)
{
    FunctionCall use(pistol_of(tanker), STR("UsePistol"));
    return use.set<UObject*>("UserActor", target) && use.invoke();
}

void TankerHose::apply(double now)
{
    for (const auto& [id, want] : m_client.tankers())
    {
        UObject* actor = m_customers.replica_vehicle(id);
        if (!actor)
        {
            continue; // applied once the replica spawns
        }
        Applied& a = m_applied[id];
        if (a.actor.Get() != actor)
        {
            a = Applied{FWeakObjectPtr(actor)}; // a new replica starts with its hose stowed (its BeginPlay)
        }
        apply_one(id, want, a);
    }
    std::erase_if(m_applied, [this](const auto& e) { return !m_client.find(e.first); });
    // The driver's task shows "Fuel delivery next to [STATION]" and marks the valve wheel while it waits at
    // the station tank for the valve, on the host only.
    bool out = false;
    for (const auto& [id, want] : m_client.tankers())
    {
        out = out || (want.flags & core::k_hose_out);
    }
    const bool automatic = out && m_markers.automatic_valve(now);
    std::set<core::NetId> waiting;
    for (const auto& [id, want] : m_client.tankers())
    {
        if (!core::waits_for_valve(want, automatic))
        {
            continue;
        }
        waiting.insert(id);
        if (!m_markers.shown(id))
        {
            m_markers.show(id, find_target(want), now);
        }
    }
    m_markers.keep(waiting);
    show_notice(!waiting.empty());
}

void TankerHose::show_notice(bool show)
{
    if (show == m_notice)
    {
        return;
    }
    UObject* manager = notice::find_manager();
    if (!manager)
    {
        return; // tried again on the next poll
    }
    UObject* line = notice::find_line(manager, notice::k_fuel_delivery);
    if (show && !line && !notice::create(manager, notice::k_fuel_delivery))
    {
        log_warn(k_system, "could not show the fuel delivery notification");
    }
    else if (!show && line)
    {
        notice::remove(manager, line);
    }
    m_notice = show;
    log_info(k_system,
             show ? "fuel delivery notification shown for the host's tanker" : "fuel delivery notification removed");
}

void TankerHose::apply_one(core::NetId id, const core::HoseState& want, Applied& a)
{
    UObject* actor = a.actor.Get();
    const bool out = want.flags & core::k_hose_out;
    if (out != a.out || (out && want.target != a.target))
    {
        UObject* target = out ? find_target(want) : actor;
        if (!target)
        {
            if (!std::exchange(a.warned, true))
            {
                log_warn(k_system, std::format("host tanker {}: no {} near the host's here; hose not shown", id,
                                               short_class_name(want.target)));
            }
        }
        else
        {
            if (!use_pistol(actor, target))
            {
                log_warn(k_system, std::format("host tanker {}: could not call UsePistol on the replica", id));
            }
            a.out = out;
            a.target = out ? want.target : std::string{};
            a.warned = false;
            log_info(k_system, std::format("host tanker {}: replica hose {}", id, out ? "out" : "stowed"));
        }
    }
    const bool pouring = want.flags & core::k_hose_pouring;
    if (pouring && !a.pouring)
    {
        UObject* sound = want.sound.empty() ? nullptr : find_or_load_object(want.sound);
        FunctionCall spawn(actor, STR("SpawnPouringSound"));
        if (sound && spawn.set<core::Vec3>("Location", want.sound_pos) && spawn.set<UObject*>("Sound", sound) &&
            spawn.invoke())
        {
            log_info(k_system, std::format("host tanker {}: pour sound on", id));
        }
        else
        {
            log_warn(k_system, std::format("host tanker {}: pour sound '{}' can't be played", id, want.sound));
        }
        a.pouring = true;
    }
    else if (!pouring && a.pouring)
    {
        FunctionCall(actor, STR("FadePouringSound")).invoke();
        a.pouring = false;
        log_info(k_system, std::format("host tanker {}: pour sound off", id));
    }
}

void TankerHose::stow(Applied& a)
{
    UObject* actor = a.actor.Get();
    if (!live_actor(actor))
    {
        return;
    }
    if (a.pouring)
    {
        FunctionCall(actor, STR("FadePouringSound")).invoke();
    }
    if (a.out)
    {
        use_pistol(actor, actor);
    }
    a = Applied{};
}

} // namespace gsscoop::game
