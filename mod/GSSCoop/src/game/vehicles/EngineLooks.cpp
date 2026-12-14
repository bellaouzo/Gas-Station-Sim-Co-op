#include "EngineLooks.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::FName;
using RC::Unreal::UObject;

UObject* part(UObject* vehicle, const wchar_t* name)
{
    return field_object(vehicle, name);
}

void call(UObject* obj, const wchar_t* function)
{
    if (obj)
    {
        FunctionCall(obj, function).invoke();
    }
}

void set_active(UObject* component, bool active)
{
    FunctionCall c(component, STR("SetActive"));
    if (c.set<bool>("bNewActive", active) && c.set<bool>("bReset", false))
    {
        c.invoke();
    }
}

void activate(UObject* component)
{
    FunctionCall c(component, STR("Activate"));
    if (c.set<bool>("bReset", false))
    {
        c.invoke();
    }
}

void play_sound(UObject* audio)
{
    FunctionCall c(audio, STR("Play"));
    if (c.set<float>("StartTime", 0.f))
    {
        c.invoke();
    }
}

void fade_in(UObject* audio, float seconds)
{
    FunctionCall c(audio, STR("FadeIn"));
    if (c.set<float>("FadeInDuration", seconds) && c.set<float>("FadeVolumeLevel", 1.f))
    {
        c.invoke();
    }
}

void fade_out(UObject* audio, float seconds)
{
    FunctionCall c(audio, STR("FadeOut"));
    if (c.set<float>("FadeOutDuration", seconds) && c.set<float>("FadeVolumeLevel", 0.f))
    {
        c.invoke();
    }
}

void light_intensity(UObject* light, float intensity)
{
    FunctionCall c(light, STR("SetIntensity"));
    if (c.set<float>("NewIntensity", intensity))
    {
        c.invoke();
    }
}

void material_scalar(UObject* material, const wchar_t* name, float value)
{
    FunctionCall c(material, STR("SetScalarParameterValue"));
    if (c.set<FName>("ParameterName", FName(name, RC::Unreal::FNAME_Add)) && c.set<float>("Value", value))
    {
        c.invoke();
    }
}

float read_float(UObject* obj, const wchar_t* name)
{
    const float* v = obj ? obj->GetValuePtrByPropertyNameInChain<float>(name) : nullptr;
    return v ? *v : 0.f;
}

} // namespace

float read_engine_rpm(UObject* vehicle)
{
    FunctionCall c(part(vehicle, STR("VehicleMovement")), STR("GetEngineRotationSpeed"));
    return c.invoke() ? c.get<float>("ReturnValue").value_or(0.f) : 0.f;
}

void start_engine_look(UObject* vehicle)
{
    // Digger_BP_C ubergraph 21478-21900, after the possession checks.
    const float intensity = read_float(vehicle, STR("FrontLightIntensity"));
    light_intensity(part(vehicle, STR("SpotLight1")), intensity);
    light_intensity(part(vehicle, STR("SpotLight2")), intensity);
    material_scalar(part(vehicle, STR("AdditionalLightsFront_MaterialInstance")), STR("Turn_On"), 1.f);
    material_scalar(part(vehicle, STR("AdditionalLightsBack_MaterialInstance")), STR("Turn_On"), 1.f);
    fade_in(part(vehicle, STR("EngineSound")), 1.f);
    play_sound(part(vehicle, STR("StartEngineSound")));
    set_active(part(vehicle, STR("DYmek2")), true);
    set_active(part(vehicle, STR("DYmek1")), true);
}

void stop_engine_look(UObject* vehicle)
{
    call(vehicle, STR("StopEngine"));
}

void engine_sound_rpm(UObject* vehicle, float rpm)
{
    FunctionCall c(part(vehicle, STR("EngineSound")), STR("SetFloatParameter"));
    if (c.set<FName>("InName", FName(STR("RPM"), RC::Unreal::FNAME_Add)) && c.set<float>("InFloat", rpm))
    {
        c.invoke();
    }
}

void boost_look(UObject* vehicle, bool on)
{
    write_bool_property(vehicle, STR("bIsBoostActive"), on);
    if (on)
    {
        call(vehicle, STR("BoostBlueprintEvent"));
    }
    else
    {
        fade_out(part(vehicle, STR("Turbo")), 1.f);
    }
}

void crash_look(UObject* vehicle)
{
    // Digger_BP_C ubergraph 26470-23369.
    activate(part(vehicle, STR("OverHeatedR")));
    activate(part(vehicle, STR("OverHeatedL")));
    write_bool_property(vehicle, STR("bEngineCrashed"), true);
    play_sound(part(vehicle, STR("CrashEngine")));
}

void fix_engine(UObject* vehicle)
{
    call(vehicle, STR("EngineFix"));
}

float read_exhaust_glow(UObject* vehicle)
{
    FunctionCall c(part(vehicle, STR("ExhaustGlowMaterial")), STR("K2_GetScalarParameterValue"));
    if (!c.set<FName>("ParameterName", FName(STR("Exhaust Temperature"), RC::Unreal::FNAME_Add)) || !c.invoke())
    {
        return 0.f;
    }
    return c.get<float>("ReturnValue").value_or(0.f);
}

void heat_look(UObject* vehicle, float glow)
{
    // EngineColor (ubergraph 27997-28829) sets the smoke from the overheat; the glow and haze are the driver's own
    // values, so they match whatever the driver's game drew.
    call(vehicle, STR("EngineColor"));
    material_scalar(part(vehicle, STR("ExhaustGlowMaterial")), STR("Exhaust Temperature"), glow);
    set_active(part(vehicle, STR("Heat1")), glow * 10.f > 4.f);
    set_active(part(vehicle, STR("Heat2")), glow * 10.f > 4.f);
}

bool has_exhaust_glow(UObject* vehicle)
{
    return part(vehicle, STR("ExhaustGlowMaterial")) != nullptr;
}

bool cool_engine(UObject* vehicle)
{
    if (read_float(vehicle, STR("CurrentOverheat")) <= 0.f)
    {
        return false;
    }
    FunctionCall c(vehicle, STR("CoolEngineOnUnposses"));
    return c.invoke();
}

} // namespace gsscoop::game
