#include "ItemActors.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/AActor.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <cmath>
#include <cstdint>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr std::uint8_t k_keep_world = 1;  // EDetachmentRule::KeepWorld

void set_physics(UObject* item, bool on)
{
    FunctionCall call(item, STR("SetItemPhysic"));
    if (call.set<bool>("bIsSimulatedPhysic", on))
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

} // namespace

bool ItemActors::is_shared(UObject* obj)
{
    if (!m_looked_up)
    {
        m_looked_up = true;
        m_product = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, STR("/Script/GSS2.GasStationProduct"));
        if (!m_product)
        {
            log_error("items", "can't find /Script/GSS2.GasStationProduct; items in hand won't sync");
        }
    }
    return m_product && obj && obj->IsA(m_product);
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
