#include "VehicleEffects.h"

#include "EngineLooks.h"
#include "game/engine/ActorRead.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"

#include <cmath>
#include <format>
#include <string>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;

constexpr const char* k_system = "vehicles";
// Its update sets DoWeDrive? from whether the local player's pawn drives, so the exhaust flaps only for the
// driver. The post hook says the same for a vehicle someone else drives.
constexpr const char* k_exhaust_update =
    "/Game/Assets/Characters/Props/Digger_SK/Exhaust_Digger_AnimBP.Exhaust_Digger_AnimBP_C:BlueprintUpdateAnimation";

std::string name_of(UObject* obj)
{
    return obj ? narrow(obj->GetName()) : std::string{"a vehicle"};
}

} // namespace

void VehicleEffects::install(HookRegistry& hooks)
{
    hooks.post(k_exhaust_update, k_system, [this](HookCall& call) { on_exhaust(call); });
}

void VehicleEffects::on_exhaust(HookCall& call)
{
    if (m_shown.empty())
    {
        return;
    }
    UObject* mesh = call.self() ? call.self()->GetOuterPrivate() : nullptr;
    UObject* actor = mesh ? mesh->GetOuterPrivate() : nullptr;
    for (const auto& [id, s] : m_shown)
    {
        if (s.engine.running() && actor && s.actor.Get() == actor)
        {
            write_bool_property(call.self(), STR("DoWeDrive?"), true);
            return;
        }
    }
}

void VehicleEffects::heard(core::NetId id, UObject* vehicle, const core::VehiclePoseMsg& msg, double now)
{
    if (!live_actor(vehicle))
    {
        return;
    }
    Shown& s = m_shown[id];
    s.actor = RC::Unreal::FWeakObjectPtr(vehicle);
    s.cooling = false;
    apply(s, vehicle, s.engine.heard(msg.flags), true);
    if (s.engine.running())
    {
        engine_sound_rpm(vehicle, msg.rpm);
    }
    if (std::fabs(msg.overheat - s.overheat) > 0.001f)
    {
        s.overheat = msg.overheat;
        const float heat = heat_look(vehicle, msg.overheat);
        const int band = heat < 0.f ? -2 : static_cast<int>(heat * 5.f);
        if (band != s.heat_band)
        {
            s.heat_band = band;
            log_info(k_system, heat < 0.f ? std::format("{}: overheat {:.2f} from the driver, but its limit can't be "
                                                        "read here",
                                                        name_of(vehicle), msg.overheat)
                                          : std::format("{}: {:.0f}% heat from the driver (overheat {:.2f}); exhaust "
                                                        "glow material {}",
                                                        name_of(vehicle), heat * 100.f, msg.overheat,
                                                        has_exhaust_glow(vehicle) ? "found" : "missing"));
        }
    }
    if (!msg.wheels.empty())
    {
        s.spin.push(msg.time, now, msg.wheels);
    }
}

void VehicleEffects::apply(Shown& s, UObject* vehicle, const core::EngineChange& change, bool engine_off)
{
    if (change.start)
    {
        start_engine_look(vehicle);
    }
    if (change.boost || change.unboost)
    {
        boost_look(vehicle, change.boost);
    }
    if (change.crash)
    {
        crash_look(vehicle);
        log_info(k_system, std::format("{} overheated in the other player's hands", name_of(vehicle)));
    }
    if (change.fix)
    {
        fix_engine(vehicle);
    }
    if (change.stop && engine_off)
    {
        stop_engine_look(vehicle);
        // It cools down here as on the driver's machine, which sends nothing more once the vehicle rests.
        s.cooling = true;
        s.overheat = -1.f;
    }
}

void VehicleEffects::ended(core::NetId id)
{
    const auto it = m_shown.find(id);
    if (it == m_shown.end())
    {
        return;
    }
    UObject* vehicle = it->second.actor.Get();
    if (live_actor(vehicle))
    {
        apply(it->second, vehicle, it->second.engine.end(), true);
    }
}

void VehicleEffects::taken(core::NetId id)
{
    const auto it = m_shown.find(id);
    if (it != m_shown.end())
    {
        release(it->second, false);
        m_shown.erase(it);
    }
}

void VehicleEffects::release(Shown& s, bool engine_off)
{
    UObject* vehicle = s.actor.Get();
    if (live_actor(vehicle))
    {
        // Possession already started the engine here, so only the boost and the crash are put right.
        apply(s, vehicle, s.engine.end(), engine_off);
    }
    s.wheels.unbind();
}

void VehicleEffects::update(double now)
{
    const bool cool = m_cool.due(now);
    for (auto& [id, s] : m_shown)
    {
        UObject* vehicle = s.actor.Get();
        if (!live_actor(vehicle))
        {
            continue;
        }
        if (!s.spin.empty() && !s.wheels_failed && !s.wheels.write(vehicle, s.spin.advance(now)))
        {
            s.wheels_failed = true;
            log_warn(k_system, std::format("could not find the wheels in the animation of {}; they stay still "
                                           "while another player drives it",
                                           name_of(vehicle)));
        }
        if (cool && s.cooling)
        {
            s.cooling = cool_engine(vehicle);
        }
    }
}

void VehicleEffects::clear()
{
    for (auto& [id, s] : m_shown)
    {
        release(s, true);
    }
    m_shown.clear();
}

} // namespace gsscoop::game
