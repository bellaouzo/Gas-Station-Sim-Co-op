#include "CarReplicas.h"

#include "CarPaint.h"
#include "game/engine/AssetLoads.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"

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
        log_info(k_system, std::format("car {} jumped {:.0f} cm on the host; placed there at once", p.id,
                                       std::sqrt(dx * dx + dy * dy + dz * dz)));
    }
}

void CarReplicas::update(UWorld* world, double now, int& spawn_budget)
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
            if (car.shown && !std::exchange(car.lost_logged, true))
            {
                log_warn(k_system, std::format("car {} was removed by this game; showing it again", id));
            }
            actor = spawn(world, id, car, pose);
            car.actor = FWeakObjectPtr(actor);
            if (!actor)
            {
                continue;
            }
            car.shown = true;
            car.placement.reset();
        }
        keep_in_place(id, car, actor);
        car.placement.place(actor, pose, now);
    }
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
    const float moved = car.placement.drift(actor);
    if (moved <= k_moved_cm)
    {
        return;
    }
    car.placement.put_back(actor);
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
    UObject* actor = m_spawner.spawn(world, car.vehicle_class, pose, [&car](UObject* spawned) {
        if (auto* setup = spawned->GetValuePtrByPropertyNameInChain<std::uint8_t>(STR("VehicleOptymalizeType")))
        {
            *setup = car.setup;
        }
    });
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
