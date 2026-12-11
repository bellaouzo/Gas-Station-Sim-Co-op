#include "BeltMotion.h"

#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"

#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "watch";

// ACashShop and its UConveyorBeltComponent
const Prop<UObject*> k_belt{L"ConveyorBeltComponent", Miss::Quiet};
const Prop<UObject*> k_belt_audio{L"BeltAudioComponent", Miss::Quiet};
const Prop<UObject*> k_start_sound{L"BeltStartRepeatSound", Miss::Quiet};
const Prop<UObject*> k_stop_sound{L"BeltStopSound", Miss::Quiet};
const Prop<float> k_push{L"PushForce", Miss::Quiet};
const Prop<float> k_push_max{L"PushForceMax", Miss::Quiet};

// The speed the game gives the belt's scroll when Shift is pressed: PushForce / PushForceMax.
float belt_speed(UObject* station)
{
    UObject* belt = k_belt.get(station).value_or(nullptr);
    const float push = belt ? k_push.get(belt).value_or(0.f) : 0.f;
    const float max = belt ? k_push_max.get(belt).value_or(0.f) : 0.f;
    return max > 0.f && push > 0.f ? push / max : 1.f;
}

void play(UObject* audio, UObject* sound)
{
    FunctionCall set(audio, STR("SetSound"));
    if (sound && set.set<UObject*>("NewSound", sound) && set.invoke())
    {
        FunctionCall call(audio, STR("Play"));
        if (call.set<float>("StartTime", 0.f))
        {
            call.invoke();
        }
    }
}

} // namespace

void BeltMotion::sync(const std::set<core::NetId>& wanted, const EntityRegistry& entities, double now)
{
    for (auto it = m_running.begin(); it != m_running.end();)
    {
        if (wanted.contains(*it))
        {
            ++it;
            continue;
        }
        if (UObject* station = entities.actor(*it))
        {
            run(station, false, now);
        }
        it = m_running.erase(it);
    }
    for (const core::NetId id : wanted)
    {
        if (m_running.contains(id))
        {
            continue;
        }
        if (UObject* station = entities.actor(id))
        {
            run(station, true, now);
            m_running.insert(id);
        }
    }
}

void BeltMotion::stop_all(const EntityRegistry& entities)
{
    for (const core::NetId id : m_running)
    {
        if (UObject* station = entities.actor(id))
        {
            run(station, false, 0.0);
        }
    }
    m_running.clear();
    m_singletons.clear();
}

void BeltMotion::run(UObject* station, bool on, double now)
{
    // The Blueprint's own scroll speed (SpeedMaterial); ConveyorActivated would start the minigame timer.
    FunctionCall speed(station, STR("OnCashSpeedChanged"));
    if (!speed.set<float>("NewCashSpeed", on ? belt_speed(station) : 0.f) || !speed.invoke())
    {
        log_warn(k_system, "CashShop_BP_C:OnCashSpeedChanged failed; the belt doesn't move here");
    }
    UObject* game_state = m_singletons.find(L"GSSGameState", now);
    const bool sound_on = game_state && read_bool_property(game_state, L"bCashRegisterSoundActive").value_or(true);
    UObject* audio = k_belt_audio.get(station).value_or(nullptr);
    if (!audio || !sound_on)
    {
        return;
    }
    if (on)
    {
        play(audio, k_start_sound.get(station).value_or(nullptr));
        return;
    }
    FunctionCall playing(audio, STR("IsPlaying"));
    if (playing.invoke() && playing.get<bool>("ReturnValue").value_or(false))
    {
        FunctionCall(audio, STR("Stop")).invoke();
    }
    play(audio, k_stop_sound.get(station).value_or(nullptr));
}

} // namespace gsscoop::game
