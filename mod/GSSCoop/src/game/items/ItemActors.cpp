#include "ItemActors.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"

#include <cmath>
#include <cstdint>
#include <format>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr std::uint8_t k_keep_world = 1; // EDetachmentRule::KeepWorld
constexpr std::uint8_t k_movable = 2;    // EComponentMobility::Movable

void set_physics(UObject* item, bool on)
{
    FunctionCall call(item, STR("SetItemPhysic"));
    if (call.set<bool>("bIsSimulatedPhysic", on))
    {
        call.invoke();
    }
}

void make_movable(UObject* item)
{
    auto** mesh = item->GetValuePtrByPropertyNameInChain<UObject*>(STR("MainMesh"));
    FunctionCall call(mesh ? *mesh : nullptr, STR("SetMobility"));
    if (call.set<std::uint8_t>("NewMobility", k_movable))
    {
        call.invoke();
    }
}

void detach(UObject* item)
{
    FunctionCall call(item, STR("K2_DetachFromActor"));
    if (call.set<std::uint8_t>("LocationRule", k_keep_world) && call.set<std::uint8_t>("RotationRule", k_keep_world) &&
        call.set<std::uint8_t>("ScaleRule", k_keep_world))
    {
        call.invoke();
    }
}

bool attached(UObject* item)
{
    FunctionCall get(item, STR("GetAttachParentActor"));
    return get.invoke() && get.get<UObject*>("ReturnValue").value_or(nullptr) != nullptr;
}

float distance(const core::Vec3& a, const core::Vec3& b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

bool bool_field(UObject* obj, const wchar_t* name)
{
    auto* prop = obj ? static_cast<FBoolProperty*>(obj->GetPropertyByNameInChain(name)) : nullptr;
    return prop && prop->GetPropertyValueInContainer(obj);
}

bool simulating(UObject* comp)
{
    FunctionCall call(comp, STR("IsSimulatingPhysics"));
    return comp && call.invoke() && call.get<bool>("ReturnValue").value_or(false);
}

std::string name_of(UObject* obj)
{
    return obj ? narrow(obj->GetName()) : "none";
}

} // namespace

std::string describe_item(UObject* item)
{
    const core::Pose pose = item_pose(item);
    auto** root = item->GetValuePtrByPropertyNameInChain<UObject*>(STR("RootComponent"));
    auto** mesh = item->GetValuePtrByPropertyNameInChain<UObject*>(STR("MainMesh"));
    UObject* comp = mesh ? *mesh : nullptr;
    auto** shown = comp ? comp->GetValuePtrByPropertyNameInChain<UObject*>(STR("StaticMesh")) : nullptr;
    auto* mobility = comp ? comp->GetValuePtrByPropertyNameInChain<std::uint8_t>(STR("Mobility")) : nullptr;
    return std::format("at ({:.0f}, {:.0f}, {:.0f}), root {}, MainMesh {} showing {}, visible {}, hidden in game {}, "
                       "actor hidden {}, attached {}, mobility {}, simulating {}",
                       pose.pos.x, pose.pos.y, pose.pos.z, name_of(root ? *root : nullptr), name_of(comp),
                       name_of(shown ? *shown : nullptr), bool_field(comp, STR("bVisible")),
                       bool_field(comp, STR("bHiddenInGame")), actor_hidden(item), attached(item),
                       mobility ? static_cast<int>(*mobility) : -1, simulating(comp));
}

bool ItemActors::is_shared(UObject* obj)
{
    if (!m_looked_up)
    {
        m_looked_up = true;
        m_product = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, STR("/Script/GSS2.GasStationProduct"));
        m_trash = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, STR("/Script/GSS2.TrashItemBase"));
        if (!m_product)
        {
            log_error("items", "can't find /Script/GSS2.GasStationProduct; products in hand won't sync");
        }
        if (!m_trash)
        {
            log_error("items", "can't find /Script/GSS2.TrashItemBase; trash in hand won't sync");
        }
    }
    return obj && ((m_product && obj->IsA(m_product)) || (m_trash && obj->IsA(m_trash)));
}

UObject* ItemActors::in_hand(UObject* pawn)
{
    auto** field = pawn ? pawn->GetValuePtrByPropertyNameInChain<UObject*>(STR("HandleActor")) : nullptr;
    UObject* actor = field ? *field : nullptr;
    return item_exists(actor) && is_shared(actor) ? actor : nullptr;
}

bool item_exists(UObject* item)
{
    return item && !item->IsUnreachable() && !item->HasAnyInternalFlags(EInternalObjectFlags::PendingKill) &&
           live_actor(item) && !actor_hidden(item);
}

core::Pose item_pose(UObject* item)
{
    core::Pose pose;
    read_pose(item, pose.pos, pose.rot);
    return pose;
}

void set_remote_controlled(UObject* item, bool remote)
{
    if (remote)
    {
        detach(item);
    }
    set_physics(item, false);
    if (remote)
    {
        // SetItemPhysic(false) makes the mesh Static, and a Static root ignores every move.
        make_movable(item);
    }
    static_cast<AActor*>(item)->SetActorEnableCollision(!remote);
}

void let_fall(UObject* item)
{
    static_cast<AActor*>(item)->SetActorEnableCollision(true);
    set_physics(item, true);
}

void drop_from_hand(UObject* pawn, UObject* item)
{
    FunctionCall clear(pawn, STR("SetHandleActor"));
    if (clear.set<UObject*>("NewHandleActor", nullptr))
    {
        clear.invoke();
    }
    detach(item);
}

UObject* find_loose(const std::string& item_class, const core::Vec3& origin, float tolerance,
                    const std::function<bool(UObject*)>& skip)
{
    std::vector<UObject*> found;
    UObjectGlobals::FindAllOf(widen(short_class_name(item_class)), found);
    UObject* best = nullptr;
    float best_distance = tolerance;
    for (UObject* obj : found)
    {
        if (!item_exists(obj) || class_path(obj) != item_class || (skip && skip(obj)))
        {
            continue;
        }
        const float d = distance(actor_location(obj), origin);
        if (d <= best_distance && !attached(obj))
        {
            best = obj;
            best_distance = d;
        }
    }
    return best;
}

} // namespace gsscoop::game
