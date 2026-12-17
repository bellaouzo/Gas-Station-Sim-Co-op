// CustomerShare, host side: finding the customers and their cars, and sending their poses, tasks and montages.
#include "CustomerActors.h"
#include "CustomerShare.h"
#include "CustomerTaskRead.h"
#include "game/customers/replicas/CarPaint.h"
#include "game/customers/replicas/CustomerAnimState.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"

#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "customers";
const Prop<std::uint8_t> k_drive_state{L"DriveState"};

void describe_car(UObject* vehicle, core::CustomerSpawnMsg& spawn)
{
    spawn.vehicle_class = class_path(vehicle);
    read_pose(vehicle, spawn.vehicle_pos, spawn.vehicle_rot);
    read_paint(vehicle, spawn);
    spawn.vehicle_setup = vehicle_setup(vehicle);
}

// Its Vehicle, or the car it is attached to (seated) if that isn't set.
UObject* car_of(UObject* pawn)
{
    if (UObject* car = actor_field(pawn, STR("Vehicle")))
    {
        return car;
    }
    FunctionCall get(pawn, STR("GetAttachParentActor"));
    UObject* parent = get.invoke() ? get.get<UObject*>("ReturnValue").value_or(nullptr) : nullptr;
    return live_actor(parent) && is_a(parent, STR("GSSWheeledVehicle")) ? parent : nullptr;
}

} // namespace

void CustomerShare::on_montage_started(UObject* mesh, UObject* montage, float rate, float start)
{
    if (!m_running || m_role != core::Role::Host || !mesh || !montage)
    {
        return;
    }
    const core::NetId id = animated_id(mesh->GetOuterPrivate());
    if (id != core::k_no_entity) // a customer, its car (the door opening) or a worker
    {
        auto msg = describe_montage(id, mesh, montage, rate, start);
        if (m_montages_seen.insert(msg.montage).second)
        {
            log_info(k_system, std::format("customer montage {} on {} sent to clients", msg.montage, msg.mesh));
        }
        m_outgoing.push(msg);
    }
}

core::NetId CustomerShare::animated_id(UObject* pawn) const
{
    if (!pawn)
    {
        return core::k_no_entity;
    }
    const core::NetId id = m_roster.id_of(handle_of(pawn));
    return id == core::k_no_entity && m_other_id ? m_other_id(handle_of(pawn)) : id;
}

std::vector<std::pair<core::NetId, UObject*>> CustomerShare::host_cars() const
{
    std::vector<std::pair<core::NetId, UObject*>> out;
    for (const auto& [handle, weak] : m_actors)
    {
        const core::NetId id = m_roster.id_of(handle);
        UObject* actor = weak.Get();
        if (actor && id != core::k_no_entity && !m_roster.find(id))
        {
            out.emplace_back(id, actor);
        }
    }
    return out;
}

UObject* CustomerShare::host_actor(core::NetId id, bool customer) const
{
    const auto it = m_by_id.find(id);
    const bool wanted = it != m_by_id.end() && (m_roster.find(id) != nullptr) == customer;
    UObject* actor = wanted ? it->second.Get() : nullptr;
    // The address of a destroyed actor may belong to a new one already.
    return actor && m_roster.id_of(handle_of(actor)) == id ? actor : nullptr;
}

core::NetId CustomerShare::host_car_id(UObject* car) const
{
    const core::NetId id = car ? m_roster.id_of(handle_of(car)) : core::k_no_entity;
    return id != core::k_no_entity && host_car(id) == car ? id : core::k_no_entity;
}

core::NetId CustomerShare::customer_id(UObject* pawn) const
{
    const core::NetId id = pawn ? m_roster.id_of(handle_of(pawn)) : core::k_no_entity;
    return m_roster.find(id) ? id : core::k_no_entity;
}

void CustomerShare::on_teleport(UObject* movement)
{
    UObject* car = movement ? actor_field(movement, STR("OwnerVehicle")) : nullptr;
    const core::NetId id = car ? m_roster.id_of(handle_of(car)) : core::k_no_entity;
    if (id == core::k_no_entity)
    {
        return;
    }
    if (k_drive_state.get(movement).value_or(0) != 0)
    {
        log_verbose(k_system, std::format("car {}: the game asked to teleport it while driving; it retries later", id));
        return;
    }
    m_jumps.mark(id);
    log_info(k_system, std::format("car {} teleported onto its road by the game; clients place it at once", id));
}

void CustomerShare::forget(core::NetId id)
{
    m_by_id.erase(id);
    m_sent.erase(id);
    m_seat_skip.forget(id);
    m_jumps.forget(id);
    m_tasks.forget(id);
    m_task_reader.forget(id);
}

void CustomerShare::track(UObject* controller)
{
    UObject* pawn = customer_of(controller);
    if (!pawn)
    {
        return;
    }
    UObject* vehicle = actor_field(pawn, STR("Vehicle"));
    // A destroyed actor's address can come back for a new one before drop_dead() notices.
    for (UObject* obj : {pawn, vehicle})
    {
        const auto it = obj ? m_actors.find(handle_of(obj)) : m_actors.end();
        if (it != m_actors.end() && !it->second.Get())
        {
            m_actors.erase(it);
            if (const core::NetId gone = m_roster.remove(handle_of(obj)); gone != core::k_no_entity)
            {
                forget(gone);
                m_outgoing.push(core::CustomerGoneMsg{gone});
            }
        }
    }

    core::CustomerSpawnMsg spawn;
    spawn.character_class = class_path(pawn);
    read_pose(pawn, spawn.pos, spawn.rot);
    if (vehicle)
    {
        describe_car(vehicle, spawn);
    }
    const auto msg =
        m_roster.add(handle_of(pawn), handle_of(vehicle), spawn, [this] { return m_entities->allocate_id(); });
    if (!msg)
    {
        return; // StartAI's second call, or a customer the start-up scan already found
    }
    m_actors[handle_of(pawn)] = FWeakObjectPtr(pawn);
    m_by_id[msg->id] = FWeakObjectPtr(pawn);
    if (vehicle)
    {
        m_actors[handle_of(vehicle)] = FWeakObjectPtr(vehicle);
        m_by_id[msg->vehicle] = FWeakObjectPtr(vehicle);
    }
    m_outgoing.push(*msg);
    log_info(k_system, std::format("customer {} spawned: {}{}", msg->id, short_name(msg->character_class),
                                   vehicle ? std::format(" in car {} ({}, {} paint values)", msg->vehicle,
                                                         short_name(msg->vehicle_class),
                                                         msg->paint_colors.size() + msg->paint_scalars.size())
                                           : std::string(" on foot")));
}

// A customer whose Vehicle wasn't set yet when StartAI announced it would float in its seat on the
// clients with no car under it, so its car is sent once it has one.
void CustomerShare::add_late_cars(SyncContext& ctx)
{
    std::vector<std::pair<UObject*, UObject*>> found;
    for (const auto& [handle, weak] : m_actors)
    {
        UObject* pawn = m_roster.on_foot(handle) ? weak.Get() : nullptr;
        if (UObject* car = pawn ? car_of(pawn) : nullptr)
        {
            found.emplace_back(pawn, car);
        }
    }
    for (const auto& [pawn, car] : found)
    {
        core::CustomerSpawnMsg desc;
        describe_car(car, desc);
        const auto msg =
            m_roster.add_vehicle(handle_of(pawn), handle_of(car), desc, [this] { return m_entities->allocate_id(); });
        if (!msg)
        {
            continue;
        }
        m_actors[handle_of(car)] = FWeakObjectPtr(car);
        m_by_id[msg->vehicle] = FWeakObjectPtr(car);
        ctx.out.broadcast(*msg);
        log_info(k_system, std::format("customer {} was announced on foot but is in car {} ({}, setup {}); sent "
                                       "again with its car",
                                       msg->id, msg->vehicle, short_name(msg->vehicle_class), msg->vehicle_setup));
    }
}

void CustomerShare::scan_existing()
{
    std::vector<UObject*> controllers;
    find_all_of(STR("AI_Human_C"), controllers);
    for (UObject* controller : controllers)
    {
        if (controller && !controller->HasAnyFlags(RF_ClassDefaultObject))
        {
            track(controller);
        }
    }
    log_info(k_system, std::format("{} customers already on the map", m_roster.customers()));
}

void CustomerShare::drop_dead(SyncContext& ctx)
{
    std::vector<core::EntityHandle> dead;
    for (const auto& [handle, weak] : m_actors)
    {
        if (!weak.Get())
        {
            dead.push_back(handle);
        }
    }
    for (const auto handle : dead)
    {
        m_actors.erase(handle);
        if (const core::NetId id = m_roster.remove(handle); id != core::k_no_entity)
        {
            forget(id);
            ctx.out.broadcast(core::CustomerGoneMsg{id});
            trace(core::LogCat::Customers, k_system, "{} gone, {} customers left", id, m_roster.customers());
        }
    }
}

void CustomerShare::send_transforms(SyncContext& ctx, double now)
{
    core::AiTransformsMsg& msg = m_poses;
    msg.poses.clear();
    msg.seq = ++m_seq;
    msg.time = now;
    core::AiSnapMsg snaps{msg.seq, now, {}};
    for (const auto& [handle, weak] : m_actors)
    {
        UObject* actor = weak.Get();
        const core::NetId id = m_roster.id_of(handle);
        if (!actor)
        {
            m_dead_seen = true;
        }
        if (!actor || id == core::k_no_entity)
        {
            continue;
        }
        std::uint8_t flags = actor_hidden(actor) ? core::k_pose_hidden : 0;
        const bool customer = m_roster.find(id) != nullptr;
        if (customer)
        {
            flags |= (attached_to_car(actor) ? core::k_pose_in_vehicle : 0) | read_anim_flags(actor);
            flags |= static_cast<std::uint8_t>((read_movement_type(actor) << core::k_pose_movement_shift) &
                                               core::k_pose_movement_mask);
        }
        core::AiPose pose{id, {}, {}, flags};
        read_pose(actor, pose.pos, pose.rot);
        core::FlagPoseGate& sent = m_sent[id];
        if (!customer && m_jumps.observe(id, pose.pos, now))
        {
            snaps.poses.push_back(pose);
            log_info(k_system,
                     std::format("car {} jumped {:.0f} cm; clients place it at once", id, m_jumps.last_step(id)));
            sent.mark_sent(now, pose.pos, pose.rot, flags);
        }
        else if (!sent.due(now, pose.pos, pose.rot, flags))
        {
            continue;
        }
        msg.poses.push_back(pose);
    }
    for (const auto& part : core::split_snaps(snaps))
    {
        ctx.out.broadcast(part, core::Channel::Reliable);
    }
    for (const auto& part : m_seat_skip.pack(msg, [this](core::NetId id) { return car_id_of(id); }, now))
    {
        ctx.out.broadcast(part, core::Channel::Unreliable);
    }
}

// Polled rather than hooked: the task functions are natives the game also calls from C++.
void CustomerShare::poll_tasks(SyncContext& ctx)
{
    for (const auto& [handle, weak] : m_actors)
    {
        const core::NetId id = m_roster.id_of(handle);
        UObject* pawn = weak.Get();
        if (!pawn || !m_roster.find(id))
        {
            continue; // gone, or a car
        }
        const auto task = m_task_reader.changed(pawn, id, *m_entities, m_arrivals);
        if (!task || !m_tasks.observe(*task))
        {
            continue;
        }
        ctx.out.broadcast(*task);
        if (log_on(core::LogCat::Customers)) // the target's name is text made for the line
        {
            log_verbose(k_system, std::format("customer {}: {} ({}), target {} (station {}), served by player {}", id,
                                              task->task, core::stage_name(core::stage_of(task->task)),
                                              target_name(pawn), task->target, task->assistant));
        }
    }
}

} // namespace gsscoop::game
