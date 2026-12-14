#pragma once
// How a player vehicle that someone else drives looks here (docs/systems/vehicles.md): its wheels from the
// angles in the driver's poses, and its engine (lights, sound, smoke, turbo, overheat glow and crash) from
// the pose flags. VehicleShare feeds it. Game thread only.
#include "core/Every.h"
#include "core/protocol/VehicleMessages.h"
#include "core/sync/EngineState.h"
#include "core/sync/WheelSpin.h"
#include "core/Types.h"
#include "WheelAnim.h"

#include <map>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class HookRegistry;
class HookCall;

class VehicleEffects
{
  public:
    void install(HookRegistry& hooks);

    // A pose from the driver, after VehicleShare wrote the axes and overheat.
    void heard(core::NetId id, RC::Unreal::UObject* vehicle, const core::VehiclePoseMsg& msg, double now);
    // The stream ended: the last pose, or the driver left or went quiet. The engine goes off; the wheels stay
    // as they were.
    void ended(core::NetId id);
    // The local player drives it now, and the game's own effects take over.
    void taken(core::NetId id);
    void update(double now);
    // Session end: everything back to the game.
    void clear();

  private:
    struct Shown
    {
        RC::Unreal::FWeakObjectPtr actor;
        core::EngineState engine;
        core::WheelSpin spin;
        WheelAnim wheels;
        bool wheels_failed{};
        bool cooling{};
        float overheat{-1.f};
        float glow{-1.f};
        int heat_band{-1}; // tenths of the exhaust glow, logged as they change
    };

    void apply(Shown& s, RC::Unreal::UObject* vehicle, const core::EngineChange& change, bool engine_off);
    void on_exhaust(HookCall& call);
    void release(Shown& s, bool engine_off);

    std::map<core::NetId, Shown> m_shown;
    core::Every m_cool{0.1};
};

} // namespace gsscoop::game
