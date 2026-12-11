#include "GarageParts.h"

#include "core/protocol/GarageMessages.h"
#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Prop.h"

#include <cstdint>
#include <Unreal/AActor.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr std::int32_t k_max_parts = 64;
const ArrayLayout k_parts{L"VehiclesParts", sizeof(void*)};
const ArrayLayout k_lit_up{L"LitUpMeshes", sizeof(void*)};

} // namespace

std::vector<UObject*> car_parts(UObject* car)
{
    std::vector<UObject*> out;
    const RawArray* parts = car ? k_parts.array(car) : nullptr;
    for (std::int32_t i = 0; parts && parts->data && i < parts->num && i < k_max_parts; ++i)
    {
        UObject* part = *reinterpret_cast<UObject**>(k_parts.entry(*parts, i));
        out.push_back(part && live_actor(part) ? part : nullptr);
    }
    return out;
}

std::vector<std::uint8_t> part_states(const std::vector<UObject*>& parts)
{
    std::vector<std::uint8_t> out;
    for (UObject* part : parts)
    {
        std::uint8_t state = 0;
        if (part && read_bool_property(part, L"bIsBroken").value_or(false))
        {
            state |= core::k_part_broken;
        }
        if (part && read_bool_property(part, L"bNeedsFixing").value_or(false))
        {
            state |= core::k_part_needs_fixing;
        }
        out.push_back(state);
    }
    return out;
}

std::vector<UObject*> broken_parts(UObject* car)
{
    std::vector<UObject*> out;
    for (UObject* part : car_parts(car))
    {
        if (part && read_bool_property(part, L"bIsBroken").value_or(false))
        {
            out.push_back(part);
        }
    }
    return out;
}

bool replacement_failed(UObject* part)
{
    return part && read_bool_property(part, L"bReplacementFailed").value_or(false);
}

bool set_part_broken(UObject* part, bool broken, bool success)
{
    if (!part)
    {
        return false;
    }
    FunctionCall call(part, STR("UpdateVehiclePart"));
    return call.set<bool>("Broken", broken) && call.set<bool>("WasFixedSuccessfully", !broken && success) &&
           call.invoke() && read_bool_property(part, L"bIsBroken") == broken;
}

bool set_part_state(UObject* part, std::uint8_t state)
{
    if (!part || !write_bool_property(part, L"bNeedsFixing", (state & core::k_part_needs_fixing) != 0))
    {
        return false;
    }
    return set_part_broken(part, (state & core::k_part_broken) != 0);
}

std::vector<UObject*> parts_in_minigames()
{
    std::vector<UObject*> cameras;
    UObjectGlobals::FindAllOf(STR("MinigameBaseCamera"), cameras);
    std::vector<UObject*> out;
    for (UObject* camera : cameras)
    {
        UObject* part = live_actor(camera) ? actor_field(camera, L"PartToFix") : nullptr;
        if (part)
        {
            out.push_back(part);
        }
    }
    return out;
}

int keep_parts_outlined(UObject* garage)
{
    if (!garage || !read_bool_property(garage, L"IsHighlightingVehicleParts_0").value_or(false))
    {
        return 0;
    }
    int restored = 0;
    const RawArray* meshes = k_lit_up.array(garage);
    for (std::int32_t i = 0; meshes && meshes->data && i < meshes->num && i < k_max_parts; ++i)
    {
        UObject* mesh = *reinterpret_cast<UObject**>(k_lit_up.entry(*meshes, i));
        if (!mesh || mesh->IsUnreachable() || read_bool_property(mesh, L"bRenderCustomDepth").value_or(true))
        {
            continue;
        }
        FunctionCall call(mesh, STR("SetRenderCustomDepth"));
        if (call.set<bool>("bValue", true) && call.invoke())
        {
            ++restored;
        }
    }
    return restored;
}

void set_part_clickable(UObject* part, bool clickable)
{
    if (part && live_actor(part))
    {
        static_cast<AActor*>(part)->SetActorEnableCollision(clickable);
    }
}

std::vector<UObject*> car_lifts()
{
    std::vector<UObject*> found;
    UObjectGlobals::FindAllOf(STR("CarLift"), found);
    std::erase_if(found, [](UObject* o) { return !live_actor(o); });
    return found;
}

UObject* lift_car(UObject* lift)
{
    return lift ? actor_field(lift, L"CurrentVehicle") : nullptr;
}

bool set_lift_car(UObject* lift, UObject* car)
{
    auto** slot = lift ? lift->GetValuePtrByPropertyNameInChain<UObject*>(STR("CurrentVehicle")) : nullptr;
    if (!slot)
    {
        return false;
    }
    *slot = car;
    return true;
}

std::optional<bool> lift_up(UObject* lift)
{
    return lift ? read_bool_property(lift, L"bIsLiftedUp") : std::nullopt;
}

UObject* lift_button(UObject* lift, int index)
{
    if (!lift || index < 0 || index > 1)
    {
        return nullptr;
    }
    auto** slot = lift->GetValuePtrByPropertyNameInChain<UObject*>(index == 0 ? STR("Button") : STR("Button1"));
    return slot ? *slot : nullptr;
}

std::optional<int> lift_button_index(UObject* lift, UObject* component)
{
    for (int i = 0; component && i < 2; ++i)
    {
        if (lift_button(lift, i) == component)
        {
            return i;
        }
    }
    return std::nullopt;
}

bool press_lift(UObject* lift, UObject* pawn, int button)
{
    UObject* component = lift_button(lift, button);
    if (!component || !pawn)
    {
        return false;
    }
    FunctionCall call(lift, STR("SimpleInteraction"));
    return call.set<UObject*>("Pawn", pawn) && call.set<UObject*>("UPrimitiveComponent", component) && call.invoke();
}

bool move_lift(UObject* lift, bool up)
{
    auto** timeline = lift ? lift->GetValuePtrByPropertyNameInChain<UObject*>(STR("MoveLift")) : nullptr;
    if (!timeline || !*timeline)
    {
        return false;
    }
    FunctionCall call(*timeline, up ? STR("Play") : STR("Reverse"));
    if (!call.invoke())
    {
        return false;
    }
    write_bool_property(lift, L"bIsLiftedUp", up);
    return true;
}

bool play_countdown(UObject* lift, UObject* pawn)
{
    std::vector<UObject*> garages;
    UObjectGlobals::FindAllOf(STR("Garage"), garages);
    UObject* widget = nullptr;
    for (UObject* garage : garages)
    {
        auto** slot =
            live_actor(garage) ? garage->GetValuePtrByPropertyNameInChain<UObject*>(STR("GameWidgetREF")) : nullptr;
        if (slot && *slot)
        {
            widget = *slot;
        }
    }
    bool ok = false;
    if (widget)
    {
        FunctionCall call(widget, STR("StartCountingAnimation"));
        ok = call.set<UObject*>("Instigator", pawn) && call.invoke();
    }
    auto** sound = lift ? lift->GetValuePtrByPropertyNameInChain<UObject*>(STR("CarLiftSound")) : nullptr;
    if (sound && *sound)
    {
        FunctionCall play(*sound, STR("Play"));
        play.invoke();
    }
    return ok;
}

} // namespace gsscoop::game
