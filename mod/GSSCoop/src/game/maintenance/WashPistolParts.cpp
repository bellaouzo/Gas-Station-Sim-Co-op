#include "WashPistolParts.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <format>
#include <Unreal/FWeakObjectPtr.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

const Prop<FWeakObjectPtr> k_held_by{L"HeldByPawn"};
const Prop<float> k_since_check{L"TimeSinceLastDistanceCheck"};
const Prop<std::int32_t> k_nozzle_index{L"NozzleIndex"};
const Prop<RawArray> k_nozzles{L"ValidNozzles"};
const Prop<UObject*> k_nozzle{L"Nozzle"};
const Prop<UObject*> k_actions_audio{L"ActionsAudioComponent"};
const Prop<UObject*> k_loop_audio{L"LoopAudioComponent"};
const Prop<UObject*> k_start_sound{L"NozzleStartSound"};
const Prop<UObject*> k_loop_sound{L"NozzleLoopSound"};
const Prop<UObject*> k_end_sound{L"NozzleEndSound"};
const Prop<bool> k_spread{L"VFXSpread"};
const Prop<UObject*> k_active_nozzle{L"ActiveNozzleData"};
const LayoutTable k_layout{
    "car wash pistol",
    {{L"/Script/GSS2.CarWashPistol",
      {&k_held_by, &k_since_check, &k_nozzle_index, &k_nozzles, &k_nozzle, &k_actions_audio, &k_loop_audio}},
     {L"/Script/GSS2.NozzleData", {&k_start_sound, &k_loop_sound, &k_end_sound, &k_spread}},
     {L"/Script/GSS2.CarWashPistolNozzle", {&k_active_nozzle}}}};

// The firing flag is the unreflected byte at 0x270, right after TimeSinceLastDistanceCheck (0x26C):
// PrimaryAction writes 1 there and StopFiring 0 (shipping exe, build 22000268).
std::uint8_t* firing_flag(UObject* pistol)
{
    auto* since = static_cast<std::uint8_t*>(k_since_check.address(pistol));
    return since ? since + sizeof(float) : nullptr;
}

UObject* nozzle_data(UObject* pistol, std::int32_t index)
{
    const RawArray* nozzles = k_nozzles.ptr(pistol);
    if (!nozzles || !nozzles->data || index < 0 || index >= nozzles->num)
    {
        return nullptr;
    }
    UObject* data = reinterpret_cast<UObject* const*>(nozzles->data)[index];
    return data && !data->IsUnreachable() ? data : nullptr;
}

UObject* nozzle_actor(UObject* pistol)
{
    return field_object(k_nozzle.object(pistol), STR("ChildActor"));
}

// The sounds come from the nozzle actor's data, as in the game's own calls.
UObject* active_data(UObject* pistol)
{
    if (UObject* data = k_active_nozzle.object(nozzle_actor(pistol)))
    {
        return data;
    }
    const auto index = k_nozzle_index.get(pistol);
    return index ? nozzle_data(pistol, *index) : nullptr;
}

bool play_sound(UObject* audio, UObject* sound)
{
    if (!audio || !sound)
    {
        return false;
    }
    FunctionCall set(audio, STR("SetSound"));
    if (!set.set<UObject*>("NewSound", sound) || !set.invoke())
    {
        return false;
    }
    FunctionCall play(audio, STR("Play"));
    return play.set<float>("StartTime", 0.f) && play.invoke();
}

} // namespace

bool check_wash_pistol_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

UObject* pistol_holder(UObject* pistol)
{
    const FWeakObjectPtr* by = k_held_by.ptr(pistol);
    return by ? by->Get() : nullptr;
}

std::optional<bool> pistol_firing(UObject* pistol)
{
    const std::uint8_t* flag = firing_flag(pistol);
    if (!flag || *flag > 1)
    {
        return std::nullopt;
    }
    return *flag != 0;
}

std::optional<std::uint8_t> pistol_nozzle(UObject* pistol)
{
    const auto index = k_nozzle_index.get(pistol);
    if (!index || *index < 0 || *index > 255)
    {
        return std::nullopt;
    }
    return static_cast<std::uint8_t>(*index);
}

bool show_nozzle(UObject* pistol, std::uint8_t index)
{
    UObject* data = nozzle_data(pistol, index);
    UObject* nozzle = nozzle_actor(pistol);
    if (!data || !nozzle || !k_nozzle_index.set(pistol, index))
    {
        return false;
    }
    FunctionCall change(nozzle, STR("ChangeNozzle"));
    const bool changed = change.set<UObject*>("NewNozzleData", data) && change.invoke();
    FunctionCall spread(pistol, STR("SetVFXSpread"));
    const bool spread_set = spread.set<bool>("NewSpread", k_spread.get(data).value_or(false)) && spread.invoke();
    return changed && spread_set;
}

bool show_spray(UObject* pistol, bool on)
{
    UObject* data = active_data(pistol);
    UObject* loop = k_loop_audio.object(pistol);
    if (on)
    {
        play_sound(k_actions_audio.object(pistol), k_start_sound.object(data));
        play_sound(loop, k_loop_sound.object(data));
    }
    else
    {
        play_sound(k_actions_audio.object(pistol), k_end_sound.object(data));
        if (loop)
        {
            FunctionCall(loop, STR("Stop")).invoke();
        }
    }
    FunctionCall vfx(pistol, STR("VFXFireActivation"));
    return vfx.set<bool>("bActivate", on) && vfx.invoke();
}

std::string tie_pistol_hose(UObject* cable, UObject* pistol)
{
    // AttachEndTo is an FComponentReference, whose first member is OtherActor.
    auto** other = cable->GetValuePtrByPropertyNameInChain<UObject*>(STR("AttachEndTo"));
    UObject* tied_to = other ? *other : nullptr;
    if (tied_to == pistol)
    {
        return {};
    }
    FunctionCall tie(cable, STR("SetAttachEndTo"));
    const bool done = tie.set<UObject*>("Actor", pistol) &&
                      tie.set<FName>("ComponentProperty", FName(STR("PistolCableLocation"), FNAME_Add)) && tie.invoke();
    return std::format("ended at {}; {}", tied_to ? narrow(tied_to->GetName()) : "its station",
                       done ? "tied it to the pistol" : "could not tie it to the pistol");
}

} // namespace gsscoop::game
