#include "ItemActors.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"

#include <cmath>
#include <cstdint>
#include <format>
#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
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

const Prop<UObject*> k_main_mesh{L"MainMesh"};
const Prop<UObject*> k_handle_actor{L"HandleActor"};
const LayoutTable k_layout{
    "items in hand", {{L"/Script/GSS2.Item", {&k_main_mesh}}, {L"/Script/GSS2.GSSCharacterBase", {&k_handle_actor}}}};
// for describe_item's log line only
const Prop<UObject*> k_root_component{L"RootComponent"};
const Prop<UObject*> k_static_mesh{L"StaticMesh"};
const Prop<std::uint8_t> k_mobility{L"Mobility"};
const Prop<bool> k_visible{L"bVisible"};
const Prop<bool> k_hidden_in_game{L"bHiddenInGame"};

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
    FunctionCall call(k_main_mesh.get(item).value_or(nullptr), STR("SetMobility"));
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
    UObject* comp = k_main_mesh.get(item).value_or(nullptr);
    const auto mobility = k_mobility.get(comp);
    return std::format("at ({:.0f}, {:.0f}, {:.0f}), root {}, MainMesh {} showing {}, visible {}, hidden in game {}, "
                       "actor hidden {}, attached {}, mobility {}, simulating {}",
                       pose.pos.x, pose.pos.y, pose.pos.z, name_of(k_root_component.get(item).value_or(nullptr)),
                       name_of(comp), name_of(k_static_mesh.get(comp).value_or(nullptr)),
                       k_visible.get(comp).value_or(false), k_hidden_in_game.get(comp).value_or(false),
                       actor_hidden(item), attached(item), mobility ? static_cast<int>(*mobility) : -1,
                       simulating(comp));
}

bool ItemActors::is_shared(UObject* obj)
{
    if (!m_looked_up)
    {
        m_looked_up = true;
        m_product = find_object_as<UClass>(STR("/Script/GSS2.GasStationProduct"));
        m_trash = find_object_as<UClass>(STR("/Script/GSS2.TrashItemBase"));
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
    UObject* actor = k_handle_actor.get(pawn).value_or(nullptr);
    return item_exists(actor) && is_shared(actor) ? actor : nullptr;
}

bool check_item_layout(std::string_view system)
{
    return check_layout(system, k_layout);
}

std::optional<UObject*> held_actor(UObject* pawn)
{
    return k_handle_actor.get(pawn);
}

bool item_exists(UObject* item)
{
    return live_actor(item) && !actor_hidden(item);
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
    // SetItemPhysic(false) makes the mesh Static, and a Static root ignores every move, including the one
    // that puts a copy where its owner's came to rest.
    make_movable(item);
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
    find_all_of(widen(short_class_name(item_class)), found);
    UObject* best = nullptr;
    float best_distance = tolerance;
    // Most of what is found shares one class, so its path is built once and not for every actor.
    UClass* wanted = nullptr;
    UClass* other = nullptr;
    for (UObject* obj : found)
    {
        if (!item_exists(obj))
        {
            continue;
        }
        UClass* cls = obj->GetClassPrivate();
        if (cls != wanted && cls != other)
        {
            (class_path(obj) == item_class ? wanted : other) = cls;
        }
        if (cls != wanted || (skip && skip(obj)))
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
