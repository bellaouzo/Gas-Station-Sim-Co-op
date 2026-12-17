#include "WalkerReplicas.h"

#include "core/sync/ItemMotion.h"
#include "core/sync/SeatedPoses.h"
#include "CustomerAnimState.h"
#include "game/engine/AssetLoads.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"

#include <format>
#include <Unreal/AActor.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/World.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "customers";
constexpr double k_spawn_retry = 2.0;
// A seated replica is put in its seat again when the host's seat for it moved this far, and now and then
// in case something here moved it.
constexpr float k_seat_cm = 0.5f;
constexpr float k_seat_deg = 0.5f;
constexpr double k_seat_refresh = 0.5;
const Prop<core::Vec3> k_velocity{L"Velocity"}; // UMovementComponent

// Meshes whose animation Blueprints handle the customer's one-off animations: the body
// (NPC_NBM_*_AnimBp, action) and the head (NBM_Head_ABP, dialog).
constexpr const wchar_t* k_anim_meshes[] = {STR("Mesh"), STR("Head_SMC")};

void set_hidden(UObject* actor, bool hidden)
{
    FunctionCall call(actor, STR("SetActorHiddenInGame"));
    if (call.set<bool>("bNewHidden", hidden))
    {
        call.invoke();
    }
    static_cast<AActor*>(actor)->SetActorEnableCollision(!hidden);
}

// The speech bubble listens to the same dialog event as the head, but in the pawn's Blueprint, which
// a replay on the head's animation Blueprint doesn't reach (docs/systems/customers.md).
void show_dialog(UObject* actor, std::int32_t dialog)
{
    FunctionCall get(field_object(actor, STR("Dialog3D")), STR("GetUserWidgetObject"));
    UObject* widget = get.invoke() ? get.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    FunctionCall call(widget, STR("OnCharacterDialogStart"));
    if (call.valid() && call.set<std::int32_t>("DialogID", dialog) && call.set<UObject*>("AICharacterBase", actor))
    {
        call.invoke();
    }
}

} // namespace

void WalkerReplicas::add(const core::CustomerSpawnMsg& spawn)
{
    add(spawn.id, spawn.character_class, core::Pose{spawn.pos, spawn.rot, {}});
    if (const auto it = m_walkers.find(spawn.id); it != m_walkers.end())
    {
        it->second.vehicle = spawn.vehicle;
    }
}

void WalkerReplicas::add(core::NetId id, const std::string& character_class, const core::Pose& start,
                         double first_spawn_at)
{
    if (id == core::k_no_entity || m_walkers.contains(id))
    {
        return;
    }
    Walker& w = m_walkers[id];
    w.character_class = character_class;
    w.start = start;
    w.next_spawn = first_spawn_at;
}

bool WalkerReplicas::adopt(core::NetId id, UObject* actor)
{
    const auto it = m_walkers.find(id);
    if (it == m_walkers.end() || it->second.actor.Get() || !actor)
    {
        return false;
    }
    attach(actor, it->second);
    it->second.skip.stagger(id);
    it->second.adopted = true;
    return true;
}

void WalkerReplicas::remove(core::NetId id)
{
    const auto it = m_walkers.find(id);
    if (it == m_walkers.end())
    {
        return;
    }
    Walker& w = it->second;
    if (w.adopted)
    {
        if (UObject* actor = w.actor.Get())
        {
            set_hidden(actor, true);
        }
    }
    else
    {
        destroy_actor(w.actor);
    }
    m_walkers.erase(it);
}

UObject* WalkerReplicas::release(core::NetId id)
{
    const auto it = m_walkers.find(id);
    if (it == m_walkers.end())
    {
        return nullptr;
    }
    Walker& w = it->second;
    UObject* actor = w.actor.Get();
    if (actor && w.movement.Get() && w.velocity)
    {
        *w.velocity = {};
    }
    m_walkers.erase(it);
    return actor;
}

void WalkerReplicas::push(const core::AiTransformsMsg& msg, double now)
{
    for (const auto& p : msg.poses)
    {
        const auto it = m_walkers.find(p.id);
        if (it == m_walkers.end())
        {
            continue;
        }
        core::PlayerTransform t;
        t.seq = msg.seq;
        t.time = msg.time;
        t.pose.pos = p.pos;
        t.pose.rot = p.rot;
        it->second.interp.push(t, now);
        it->second.hidden = (p.flags & core::k_pose_hidden) != 0;
        it->second.in_car = (p.flags & core::k_pose_in_vehicle) != 0;
        it->second.anim_flags = p.flags & core::k_pose_anim_flags;
        it->second.movement_type =
            static_cast<std::uint8_t>((p.flags & core::k_pose_movement_mask) >> core::k_pose_movement_shift);
    }
}

void WalkerReplicas::update(UWorld* world, double now, const CarReplicas& cars, int& spawn_budget,
                            const core::PlaceView& view)
{
    if (!world)
    {
        return;
    }
    for (auto& [id, w] : m_walkers)
    {
        const core::Pose pose = w.interp.sample(now).value_or(w.start);
        UObject* actor = w.actor.Get();
        if (!actor)
        {
            if (now < w.next_spawn || spawn_budget <= 0 || !class_ready(world, w.character_class, now))
            {
                continue;
            }
            --spawn_budget;
            w.next_spawn = now + k_spawn_retry;
            actor = spawn(world, id, w, pose);
            if (!actor)
            {
                continue;
            }
        }
        move(actor, w, pose, now, cars, view.stride(pose.pos));
    }
}

void WalkerReplicas::play(const core::CustomerAnimMsg& anim)
{
    const auto it = m_walkers.find(anim.id);
    UObject* actor = it != m_walkers.end() ? it->second.actor.Get() : nullptr;
    if (!actor)
    {
        return;
    }
    const bool action = anim.kind == core::CustomerAnimKind::Action;
    const wchar_t* handler = action ? STR("OnStartActionAnim_Event_0") : STR("OnStartDialogAnim_Event_0");
    for (const wchar_t* mesh_name : k_anim_meshes)
    {
        FunctionCall get(field_object(actor, mesh_name), STR("GetAnimInstance"));
        UObject* instance = get.invoke() ? get.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
        FunctionCall call(instance, handler);
        if (call.valid() && call.set<std::int32_t>(action ? "ActionID" : "DialogID", anim.anim) &&
            call.set<UObject*>("AICharacterBase", actor))
        {
            call.invoke();
        }
    }
    if (!action)
    {
        show_dialog(actor, anim.anim);
    }
}

void WalkerReplicas::play_montage(const core::CustomerMontageMsg& msg)
{
    const auto it = m_walkers.find(msg.id);
    UObject* actor = it != m_walkers.end() ? it->second.actor.Get() : nullptr;
    if (actor && !game::play_montage(actor, msg) && m_missing_montages.insert(msg.montage).second)
    {
        log_warn(k_system, std::format("can't play montage {} on {}", msg.montage, msg.mesh));
    }
}

UObject* WalkerReplicas::actor(core::NetId id) const
{
    const auto it = m_walkers.find(id);
    return it == m_walkers.end() ? nullptr : it->second.actor.Get();
}

std::vector<std::pair<core::NetId, std::string>> WalkerReplicas::unattached() const
{
    std::vector<std::pair<core::NetId, std::string>> out;
    for (const auto& [id, w] : m_walkers)
    {
        if (!w.actor.Get())
        {
            out.emplace_back(id, w.character_class);
        }
    }
    return out;
}

UObject* WalkerReplicas::adopted_actor(core::NetId id) const
{
    const auto it = m_walkers.find(id);
    return it != m_walkers.end() && it->second.adopted ? it->second.actor.Get() : nullptr;
}

core::NetId WalkerReplicas::id_of(UObject* actor) const
{
    for (const auto& [id, w] : m_walkers)
    {
        if (actor && w.actor.Get() == actor)
        {
            return id;
        }
    }
    return core::k_no_entity;
}

void WalkerReplicas::clear()
{
    for (auto& [id, w] : m_walkers)
    {
        if (!w.adopted)
        {
            destroy_actor(w.actor);
        }
        else if (UObject* movement = w.movement.Get())
        {
            set_component_tick(movement, true);
        }
    }
    m_walkers.clear();
}

UObject* WalkerReplicas::spawn(UWorld* world, core::NetId id, Walker& w, const core::Pose& pose)
{
    UObject* actor = m_spawner.spawn(world, w.character_class, pose);
    if (!actor)
    {
        return nullptr;
    }
    attach(actor, w);
    w.skip.stagger(id);
    trace(core::LogCat::Customers, k_system, "customer {} ({}) shown", id, short_class_name(w.character_class));
    return actor;
}

void WalkerReplicas::attach(UObject* actor, Walker& w)
{
    // Without a controller the movement component would zero the velocity the animation reads.
    UObject* movement = field_object(actor, STR("CharacterMovement"));
    if (movement)
    {
        set_component_tick(movement, false);
    }
    w.movement = FWeakObjectPtr(movement);
    w.velocity = k_velocity.ptr(movement);
    w.still = false;
    w.placement.reset();
    w.fresh = true;
    w.actor = FWeakObjectPtr(actor);
    w.hidden_shown = false;
    w.seated = FWeakObjectPtr();
    w.last_time = -1.0;
}

void WalkerReplicas::move(UObject* actor, Walker& w, const core::Pose& pose, double now, const CarReplicas& cars,
                          int stride)
{
    UObject* car = w.in_car ? cars.actor(w.vehicle) : nullptr;
    w.anim.write(actor, w.anim_flags, w.movement_type);
    if (w.hidden != w.hidden_shown)
    {
        w.hidden_shown = w.hidden;
        set_hidden(actor, w.hidden);
    }
    UObject* seated = w.seated.Get();
    if (car && car != seated)
    {
        w.placement.reset();
        w.placement.place(actor, pose, now);
        seat_in_car(actor, car); // from here the car carries it, like the host's customer
        w.seated = FWeakObjectPtr(car);
        w.seat_placed = false;
        w.still = true; // seating zeroed the velocity
        return;
    }
    if (!car && seated)
    {
        leave_car(actor);
        w.seated = FWeakObjectPtr();
        w.last_time = -1.0;
        w.placement.reset();
        w.fresh = true;
    }
    if (car)
    {
        keep_seat(actor, w, pose, now, cars);
        return;
    }
    if (!w.skip.due(stride) && !w.fresh)
    {
        return;
    }
    w.fresh = false;
    set_velocity(w, pose, now, w.placement.place(actor, pose, now));
}

// Attached, the replica rides with its car. Placing it again every frame because its world pose changed
// would move it twice; it is placed only when its seat in the car does (getting in, shifting).
void WalkerReplicas::keep_seat(UObject* actor, Walker& w, const core::Pose& pose, double now, const CarReplicas& cars)
{
    core::Pose car_target;
    core::Pose car_shown;
    if (!cars.poses(w.vehicle, car_target, car_shown))
    {
        w.placement.place(actor, pose, now);
        return;
    }
    const core::Pose seat = core::seat_in(car_target, pose);
    if (w.seat_placed && now < w.seat_refresh &&
        !core::pose_moved(seat.pos, seat.rot, w.seat.pos, w.seat.rot, k_seat_cm, k_seat_deg))
    {
        return;
    }
    // From where the replica car is, which for a far car can be a frame or two behind the host's pose.
    place_actor(actor, core::rider_at(car_shown, seat));
    w.seat = seat;
    w.seat_placed = true;
    w.seat_refresh = now + k_seat_refresh;
}

void WalkerReplicas::set_velocity(Walker& w, const core::Pose& pose, double now, bool moved)
{
    const double last_time = w.last_time;
    const core::Vec3 last_pos = w.last_pos;
    w.last_pos = pose.pos;
    w.last_time = now;
    core::Vec3* velocity = w.movement.Get() ? w.velocity : nullptr;
    if (!velocity || last_time < 0.0 || now <= last_time || (!moved && w.still))
    {
        return;
    }
    if (moved)
    {
        const auto inv = static_cast<float>(1.0 / (now - last_time));
        *velocity = {(pose.pos.x - last_pos.x) * inv, (pose.pos.y - last_pos.y) * inv, (pose.pos.z - last_pos.z) * inv};
    }
    else
    {
        *velocity = {};
    }
    w.still = !moved;
}

} // namespace gsscoop::game
