#include "ToggleTable.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"
#include "StationPower.h"

#include <cstring>
#include <format>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr std::string_view k_lever_clicks[] = {
    "/Game/Blueprints/Buildings/OpenMagazine.OpenMagazine_C:SimpleInteraction"};
constexpr std::string_view k_side_door_clicks[] = {
    "/Game/Blueprints/Gameplay/MagazineDoor_BP.MagazineDoor_BP_C:SimpleInteraction"};
constexpr std::string_view k_sign_clicks[] = {
    "/Game/Blueprints/Buildings/OpenGasStation.OpenGasStation_C:SimpleInteraction"};
constexpr std::string_view k_wash_lever_clicks[] = {
    "/Game/Blueprints/Buildings/CarWashLever_BP.CarWashLever_BP_C:SimpleInteraction"};
constexpr std::string_view k_generic_lever_clicks[] = {
    "/Game/Blueprints/Buildings/GenericLever_BP.GenericLever_BP_C:SimpleInteraction"};
constexpr std::string_view k_door_clicks[] = {
    "/Game/Blueprints/Interactables/SewerDoor_01_BP.SewerDoor_01_BP_C:SimpleInteraction",
    "/Game/Blueprints/Interactables/SewerDoor_02_BP.SewerDoor_02_BP_C:SimpleInteraction",
    "/Game/Blueprints/Interactables/Sewer_LockedDoor_BP.Sewer_LockedDoor_BP_C:SimpleInteraction",
    "/Game/Blueprints/Interactables/SewerManhole_01_BP.SewerManhole_01_BP_C:SimpleInteraction"};
constexpr std::string_view k_generator_clicks[] = {
    "/Game/DesertGasStation/BP/Generator_BP.Generator_BP_C:SimpleInteraction"};
constexpr std::string_view k_switch_clicks[] = {
    "/Game/Blueprints/Interactables/Sewer_SwitchElectro_BP.Sewer_SwitchElectro_BP_C:SimpleInteraction",
    "/Game/Blueprints/Interactables/SewerValve_01_BP.SewerValve_01_BP_C:SimpleInteraction"};

// MagazineDoor_BP_C:TryUnlockDoor destroys these; a save with the door unlocked has none of them.
constexpr const wchar_t* k_side_door_lock_parts[] = {L"LockUp", L"LockDown", L"StaticMesh", L"StaticMesh1",
                                                     L"StaticMesh2"};

// Closing the station sends every customer home; replicas are the host's to send.
constexpr std::string_view k_go_home = "/Game/Blueprints/AICharacters/AIHumanBase_BP.AIHumanBase_BP_C:GoToHome";

// The warehouse lever toggles GSSGameState.bMagazineEnabled, which the big doors' anim Blueprint follows;
// the delivery truck can only drive in on the host once the host's doors are open.
constexpr ToggleEntry k_entries[] = {
    {"warehouse door lever",
     L"OpenMagazine_C",
     k_lever_clicks,
     L"bMagazineEnabled",
     true,
     L"ActiveStation",
     ApplyArg::None,
     true,
     nullptr,
     {}},
    {"warehouse side door",
     L"MagazineDoor_BP_C",
     k_side_door_clicks,
     L"bDoorOpened",
     false,
     L"OpenDoor",
     ApplyArg::Instigator,
     false,
     L"bUnLocked",
     {},
     L"TryUnlockDoor",
     7},
    {"station open sign", L"OpenGasStation_C", k_sign_clicks, L"bIsBuildingOpen", false, L"SimpleInteraction",
     ApplyArg::Pawn, false, nullptr, k_go_home},
    {"car wash lever",
     L"CarWashLever_BP_C",
     k_wash_lever_clicks,
     L"LeverIsOn",
     false,
     L"SimpleInteraction",
     ApplyArg::Pawn,
     false,
     nullptr,
     {}},
    {"car wash auto lever",
     L"GenericLever_BP_C",
     k_generic_lever_clicks,
     L"LeverIsOn",
     false,
     L"SimpleInteraction",
     ApplyArg::Pawn,
     false,
     nullptr,
     {}},
    {"sewer door",
     L"Door",
     k_door_clicks,
     L"ActiveDoorState",
     false,
     L"SetDoorState",
     ApplyArg::NewState,
     true,
     nullptr,
     {}},
    {"sewer switch",
     L"Switch",
     k_switch_clicks,
     L"ActiveSwitchState",
     false,
     L"SetSwitchState",
     ApplyArg::NewState,
     true,
     nullptr,
     {}},
    {"warehouse side door lock",
     L"MagazineDoor_BP_C",
     {},
     L"bUnLocked",
     false,
     nullptr,
     ApplyArg::None,
     true,
     nullptr,
     {},
     nullptr,
     -1,
     k_side_door_lock_parts},
    // Power only ever comes on: ElectrocityEvent_C turns it on and nothing turns it off.
    {"station generator",
     L"Generator_BP_C",
     k_generator_clicks,
     L"HasElectrocity",
     false,
     nullptr,
     ApplyArg::None,
     false,
     nullptr,
     {},
     nullptr,
     -1,
     {},
     true,
     apply_station_power},
};

// A row's state: a bool, or a one-byte enum.
class ToggleState : public PropBase
{
  public:
    explicit ToggleState(const wchar_t* name) : PropBase(name, 1) {}

    std::optional<std::uint8_t> get(UObject* owner) const
    {
        FProperty* prop = property(owner);
        if (!prop)
        {
            return std::nullopt;
        }
        if (prop->IsA<FBoolProperty>())
        {
            return static_cast<std::uint8_t>(static_cast<FBoolProperty*>(prop)->GetPropertyValueInContainer(owner));
        }
        return *prop->ContainerPtrToValuePtr<std::uint8_t>(owner);
    }

    bool set(UObject* owner, std::uint8_t state) const
    {
        FProperty* prop = property(owner);
        if (!prop)
        {
            return false;
        }
        if (prop->IsA<FBoolProperty>())
        {
            static_cast<FBoolProperty*>(prop)->SetPropertyValueInContainer(owner, state != 0);
        }
        else
        {
            *prop->ContainerPtrToValuePtr<std::uint8_t>(owner) = state;
        }
        return true;
    }
};

const ToggleState k_magazine_enabled{L"bMagazineEnabled"};
const ToggleState k_door_opened{L"bDoorOpened"};
const ToggleState k_building_open{L"bIsBuildingOpen"};
const ToggleState k_lever_on{L"LeverIsOn"};
const ToggleState k_door_state{L"ActiveDoorState"};
const ToggleState k_switch_state{L"ActiveSwitchState"};
const ToggleState k_unlocked{L"bUnLocked"};
const ToggleState k_has_power{L"HasElectrocity"};
const ToggleState* const k_states[] = {&k_magazine_enabled, &k_door_opened,  &k_building_open, &k_lever_on,
                                       &k_door_state,       &k_switch_state, &k_unlocked,      &k_has_power};

const LayoutTable k_layout{
    "doors, levers and switches",
    {{L"/Script/GSS2.GSSGameState", {&k_magazine_enabled}},
     {L"/Script/GSS2.InteractableBuilding", {&k_building_open}},
     {L"/Script/GSS2.Door", {&k_door_state}},
     {L"/Script/GSS2.Switch", {&k_switch_state}},
     {L"/Script/GSS2.Generator", {&k_has_power}},
     {L"/Game/Blueprints/Gameplay/MagazineDoor_Base_BP.MagazineDoor_Base_BP_C", {&k_door_opened, &k_unlocked}},
     {L"/Game/Blueprints/Buildings/CarWashLever_BP.CarWashLever_BP_C", {&k_lever_on}},
     {L"/Game/Blueprints/Buildings/GenericLever_BP.GenericLever_BP_C", {&k_lever_on}}}};

const ToggleState* state_named(const wchar_t* name)
{
    for (const ToggleState* state : k_states)
    {
        if (name && std::wcscmp(state->name(), name) == 0)
        {
            return state;
        }
    }
    return nullptr;
}

UObject* state_owner(const ToggleEntry& entry, UObject* actor, UObject* game_state)
{
    return entry.state_on_game_state ? game_state : actor;
}

} // namespace

std::span<const ToggleEntry> toggle_entries()
{
    return k_entries;
}

bool check_toggle_layout(std::string_view system)
{
    bool rows_ok = true;
    for (const ToggleEntry& entry : k_entries)
    {
        if (!state_named(entry.state_field) || (entry.forward_if && !state_named(entry.forward_if)))
        {
            log_error(system, std::format("the {} row's field isn't in the layout table", entry.name));
            rows_ok = false;
        }
    }
    return check_layout(system, k_layout) && rows_ok;
}

std::optional<std::uint8_t> read_toggle(const ToggleEntry& entry, UObject* actor, UObject* game_state)
{
    const ToggleState* state = state_named(entry.state_field);
    return state ? state->get(state_owner(entry, actor, game_state)) : std::nullopt;
}

bool write_toggle(const ToggleEntry& entry, UObject* actor, UObject* game_state, std::uint8_t state)
{
    const ToggleState* field = state_named(entry.state_field);
    return field && field->set(state_owner(entry, actor, game_state), state);
}

bool apply_toggle(const ToggleEntry& entry, UObject* actor, UObject* game_state, UObject* pawn, std::uint8_t state)
{
    if (!entry.lock_parts.empty())
    {
        return state != 0 && unlock_toggle(entry, actor);
    }
    if (entry.apply_fn)
    {
        return entry.apply_fn(actor, game_state, state);
    }
    FunctionCall call(actor, entry.apply);
    switch (entry.arg)
    {
    case ApplyArg::None:
        break;
    case ApplyArg::Pawn:
        call.set<UObject*>("Pawn", pawn);
        break;
    case ApplyArg::Instigator:
        call.set<UObject*>("Instigator", pawn);
        break;
    case ApplyArg::NewState:
        call.set<std::uint8_t>("NewState", state);
        break;
    }
    return call.valid() && call.invoke();
}

bool click_toggle(UObject* actor, UObject* pawn)
{
    FunctionCall click(actor, STR("SimpleInteraction"));
    return click.set<UObject*>("Pawn", pawn) && click.invoke();
}

bool forwards_click(const ToggleEntry& entry, UObject* actor)
{
    if (!entry.forward_if)
    {
        return true;
    }
    const ToggleState* flag = state_named(entry.forward_if);
    return flag && flag->get(actor).value_or(0) != 0;
}

bool try_unlock(const ToggleEntry& entry, UObject* actor)
{
    if (!entry.try_unlock)
    {
        return false;
    }
    FunctionCall call(actor, entry.try_unlock);
    return call.invoke() && call.get<bool>("Unlocked").value_or(false);
}

bool unlock_toggle(const ToggleEntry& lock, UObject* actor)
{
    if (!write_toggle(lock, actor, nullptr, 1))
    {
        return false;
    }
    for (const wchar_t* name : lock.lock_parts)
    {
        UObject* part = field_object(actor, name);
        if (part && !part->HasAnyInternalFlags(EInternalObjectFlags::PendingKill))
        {
            FunctionCall destroy(part, STR("K2_DestroyComponent"));
            if (destroy.set<UObject*>("Object", actor))
            {
                destroy.invoke();
            }
        }
    }
    return true;
}

} // namespace gsscoop::game
