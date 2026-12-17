#include "CarReplicas.h"

#include "ActorPose.h"
#include "CarPaint.h"
#include "core/sync/ItemMotion.h"
#include "game/engine/AssetLoads.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"

#include <cmath>
#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/World.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "customers";
constexpr double k_spawn_retry = 2.0;
constexpr float k_moved_cm = 2.f;
constexpr float k_turned_deg = 2.f;
// A pose this close to the one shown isn't worth moving the car and all its parts for.
constexpr float k_same_cm = 0.05f;
constexpr float k_same_deg = 0.02f;
const Prop<std::uint8_t> k_setup{L"VehicleOptymalizeType"}; // AGSSWheeledVehicle

// The replica only follows the host: no physics, no driving logic of its own.
void make_inert(UObject* actor)
{
    if (UObject* root = field_object(actor, STR("RootComponent")))
    {
        FunctionCall physics(root, STR("SetSimulatePhysics"));
        if (physics.set<bool>("bSimulate", false))
        {
            physics.invoke();
        }
    }
    if (UObject* movement = field_object(actor, STR("VehicleMovement")))
    {
        FunctionCall(movement, STR("Deactivate")).invoke();
        set_component_tick(movement, false);
    }
}

} // namespace

void make_car_inert(UObject* car)
{
    make_inert(car);
}

void CarReplicas::add(const core::CustomerSpawnMsg& spawn)
{
    if (spawn.vehicle == core::k_no_entity || spawn.vehicle_class.empty() || m_cars.contains(spawn.vehicle))
    {
        return; // a second passenger names a car we already have
    }
    Car& car = m_cars[spawn.vehicle];
    car.vehicle_class = spawn.vehicle_class;
    car.paint_colors = spawn.paint_colors;
    car.paint_scalars = spawn.paint_scalars;
    car.setup = spawn.vehicle_setup;
    car.start.pos = spawn.vehicle_pos;
    car.start.rot = spawn.vehicle_rot;
}

void CarReplicas::remove(core::NetId id)
{
    const auto it = m_cars.find(id);
    if (it != m_cars.end())
    {
        destroy_actor(it->second.actor);
        m_cars.erase(it);
    }
}

void CarReplicas::push(const core::AiTransformsMsg& msg, double now)
{
    for (const auto& p : msg.poses)
    {
        const auto it = m_cars.find(p.id);
        if (it != m_cars.end())
        {
            core::PlayerTransform t;
            t.seq = msg.seq;
            t.time = msg.time;
            t.pose.pos = p.pos;
            t.pose.rot = p.rot;
            it->second.interp.push(t, now);
        }
    }
}

void CarReplicas::snap(const core::AiSnapMsg& msg, double now)
{
    for (const auto& p : msg.poses)
    {
        const auto it = m_cars.find(p.id);
        if (it == m_cars.end())
        {
            continue;
        }
        Car& car = it->second;
        const core::Vec3 from = car.interp.sample(now).value_or(car.start).pos;
        const float dx = p.pos.x - from.x;
        const float dy = p.pos.y - from.y;
        const float dz = p.pos.z - from.z;
        core::PlayerTransform t;
        t.seq = msg.seq;
        t.time = msg.time;
        t.pose.pos = p.pos;
        t.pose.rot = p.rot;
        car.interp.cut(t, now);
        car.settle.reset();
        car.placed = false; // shown there on the next frame, near or far
        log_info(k_system, std::format("car {} jumped {:.0f} cm on the host; placed there at once", p.id,
                                       std::sqrt(dx * dx + dy * dy + dz * dz)));
    }
}

void CarReplicas::update(UWorld* world, double now, int& spawn_budget, const core::PlaceView& view)
{
    if (!world)
    {
        return;
    }
    for (auto& [id, car] : m_cars)
    {
        const core::Pose sampled = car.interp.sample(now).value_or(car.start);
        const core::Pose pose = car.settle.apply(sampled, car.interp.newest().value_or(sampled), now);
        if (const float jump = car.settle.started_jump(); jump > 0.f && !std::exchange(car.jump_logged, true))
        {
            log_info(k_system,
                     std::format("car {} jumped {:.0f} cm on the host after standing still; eased in here", id, jump));
        }
        UObject* actor = car.actor.Get();
        if (!actor)
        {
            if (now < car.next_spawn || spawn_budget <= 0 || !class_ready(world, car.vehicle_class, now))
            {
                continue;
            }
            --spawn_budget;
            car.next_spawn = now + k_spawn_retry;
            if (car.was_shown && !std::exchange(car.lost_logged, true))
            {
                log_warn(k_system, std::format("car {} was removed by this game; showing it again", id));
            }
            actor = spawn(world, id, car, pose);
            car.actor = FWeakObjectPtr(actor);
            if (!actor)
            {
                continue;
            }
            car.was_shown = true;
            car.placed = false;
            car.skip.stagger(id);
        }
        car.target = pose;
        if (!car.placed)
        {
            put(car, actor, pose);
            continue;
        }
        if (!car.skip.due(view.stride(pose.pos)))
        {
            continue;
        }
        keep_in_place(id, car, actor);
        if (core::pose_moved(pose.pos, pose.rot, car.shown.pos, car.shown.rot, k_same_cm, k_same_deg))
        {
            put(car, actor, pose);
        }
    }
}

void CarReplicas::put(Car& car, UObject* actor, const core::Pose& pose)
{
    place_actor(actor, pose);
    car.shown = pose;
    car.placed = true;
    quick_pose(actor, car.read_pos, car.read_rot);
}

bool CarReplicas::poses(core::NetId id, core::Pose& target, core::Pose& shown) const
{
    const auto it = m_cars.find(id);
    if (it == m_cars.end() || !it->second.placed || !it->second.actor.Get())
    {
        return false;
    }
    target = it->second.target;
    shown = it->second.shown;
    return true;
}

void CarReplicas::put_back(core::NetId id)
{
    const auto it = m_cars.find(id);
    if (it != m_cars.end())
    {
        keep_in_place(id, it->second, it->second.actor.Get());
    }
}

void CarReplicas::keep_in_place(core::NetId id, Car& car, UObject* actor)
{
    if (!car.placed || !actor)
    {
        return;
    }
    core::Vec3 pos;
    core::Rot3 rot;
    quick_pose(actor, pos, rot);
    if (!core::pose_moved(pos, rot, car.read_pos, car.read_rot, k_moved_cm, k_turned_deg))
    {
        return;
    }
    const float dx = pos.x - car.read_pos.x;
    const float dy = pos.y - car.read_pos.y;
    const float dz = pos.z - car.read_pos.z;
    const float moved = std::sqrt(dx * dx + dy * dy + dz * dz);
    put(car, actor, car.shown);
    if (!std::exchange(car.moved_logged, true))
    {
        log_info(k_system,
                 std::format("car {} was moved {:.0f} cm by the game here; put it back on the host's pose", id, moved));
    }
}

UObject* CarReplicas::actor(core::NetId id) const
{
    const auto it = m_cars.find(id);
    return it != m_cars.end() ? it->second.actor.Get() : nullptr;
}

void CarReplicas::clear()
{
    for (auto& [id, car] : m_cars)
    {
        destroy_actor(car.actor);
    }
    m_cars.clear();
}

UObject* CarReplicas::spawn(UWorld* world, core::NetId id, const Car& car, const core::Pose& pose)
{
    // Before BeginPlay, which removes the parts a car of another job doesn't need (the fuel cap, ...).
    UObject* actor =
        m_spawner.spawn(world, car.vehicle_class, pose, [&car](UObject* spawned) { k_setup.set(spawned, car.setup); });
    if (!actor)
    {
        return nullptr;
    }
    make_inert(actor);
    // BeginPlay already gave the replica its own random colour; paint it like the host's car.
    const std::size_t painted = apply_paint(actor, car.paint_colors, car.paint_scalars);
    log_info(k_system, std::format("car {} ({}, setup {}) shown, {} of {} paint values applied", id,
                                   short_class_name(car.vehicle_class), car.setup, painted,
                                   car.paint_colors.size() + car.paint_scalars.size()));
    return actor;
}

} // namespace gsscoop::game
