#include "CustomerShare.h"

#include "core/DumpText.h"
#include "core/Version.h"
#include "CustomerActors.h"
#include "CustomerTaskRead.h"
#include "game/customers/replicas/CarPaint.h"
#include "game/customers/replicas/CustomerAnimState.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/ReplicaSpawn.h"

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
// Fires twice per customer, once the pawn, its car and its first task exist (customers.md, Spawn).
constexpr const char* k_start_ai = "/Game/Blueprints/AI/Humans/AI_Human.AI_Human_C:StartAI";
// Puts a stopped car on its road at the point nearest the location. A driving car is retried later
// through a timer that calls the same UFunction (vehicles.md, Stuck cars).
constexpr const char* k_teleport = "/Script/GSS2.NewVehicleMovementComponent:TeleportToLocation";
const Prop<std::uint8_t> k_drive_state{L"DriveState"};

// The customer animation Blueprints' handlers for one-off animations, and the argument each takes.
struct AnimHook
{
    const char* path;
    core::CustomerAnimKind kind;
    const char* param;
};
constexpr AnimHook k_anim_hooks[] = {
    {"/Game/Assets/Characters/NewBaseMesh/Female/"
     "NPC_NBM_Female_AnimBp.NPC_NBM_Female_AnimBp_C:OnStartActionAnim_Event_0",
     core::CustomerAnimKind::Action, "ActionID"},
    {"/Game/Assets/Characters/NewBaseMesh/NPC_NBM_Male_AnimBp.NPC_NBM_Male_AnimBp_C:OnStartActionAnim_Event_0",
     core::CustomerAnimKind::Action, "ActionID"},
    {"/Game/Assets/Characters/Animations/AnimBp/NPC_Ai_MAsterAnimBp.NPC_Ai_MasterAnimBp_C:OnStartActionAnim_Event_0",
     core::CustomerAnimKind::Action, "ActionID"},
    {"/Game/Assets/Characters/NewBaseMesh/NBM_Head_ABP.NBM_Head_ABP_C:OnStartDialogAnim_Event_0",
     core::CustomerAnimKind::Dialog, "DialogID"},
};

// Both ways a Blueprint starts a montage: the "Play Montage" node and a direct Montage_Play.
constexpr const char* k_play_montage_node =
    "/Script/AnimGraphRuntime.PlayMontageCallbackProxy:CreateProxyObjectForPlayMontage";
constexpr const char* k_montage_play = "/Script/Engine.AnimInstance:Montage_Play";

// Car-entry notifies move and turn the customer into the seat. On a replica they fight the host's
// pose, so a client that shows replicas skips them.
constexpr const char* k_seat_notifies[] = {
    "/Game/Assets/Characters/Blueprints/Notifies/ANS_CarEnterWarp.ANS_CarEnterWarp_C:Received_NotifyBegin",
    "/Game/Assets/Characters/Blueprints/Notifies/ANS_CarEnterWarp.ANS_CarEnterWarp_C:Received_NotifyTick",
    "/Game/Assets/Characters/Blueprints/Notifies/ANS_CarEnterWarp.ANS_CarEnterWarp_C:Received_NotifyEnd",
    "/Game/Assets/Characters/Blueprints/Notifies/ANS_CarOrient.ANS_CarOrient_C:Received_NotifyTick",
};

std::string short_name(const std::string& path)
{
    const auto dot = path.rfind('.');
    return dot == std::string::npos ? path : path.substr(dot + 1);
}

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

void CustomerShare::install(HookRegistry& hooks)
{
    m_arrivals.install(hooks, k_system, [this] { return m_running && m_role == core::Role::Host; });
    hooks.post(k_start_ai, k_system, [this](HookCall& call) {
        if (m_running && m_role == core::Role::Host)
        {
            track(call.self());
        }
    });
    hooks.post(k_teleport, k_system, [this](HookCall& call) {
        if (m_running && m_role == core::Role::Host)
        {
            on_teleport(call.self());
        }
    });
    // Both run for every montage in the game, so a machine that isn't hosting leaves before reading anything.
    hooks.post(k_play_montage_node, k_system, [this](HookCall& call) {
        if (!m_running || m_role != core::Role::Host)
        {
            return;
        }
        on_montage_started(call.get<UObject*>("InSkeletalMeshComponent").value_or(nullptr),
                           call.get<UObject*>("MontageToPlay").value_or(nullptr),
                           call.get<float>("PlayRate").value_or(1.f),
                           call.get<float>("StartingPosition").value_or(0.f));
    });
    hooks.post(k_montage_play, k_system, [this](HookCall& call) {
        if (!m_running || m_role != core::Role::Host)
        {
            return;
        }
        UObject* instance = call.self();
        on_montage_started(
            instance ? instance->GetOuterPrivate() : nullptr, call.get<UObject*>("MontageToPlay").value_or(nullptr),
            call.get<float>("InPlayRate").value_or(1.f), call.get<float>("InTimeToStartMontageAt").value_or(0.f));
    });
    for (const char* path : k_seat_notifies)
    {
        hooks.block(path, k_system, [this](HookCall&) { return m_show_cars; });
    }
    for (const auto& hook : k_anim_hooks)
    {
        hooks.post(hook.path, k_system, [this, hook](HookCall& call) {
            if (!m_running || m_role != core::Role::Host)
            {
                return;
            }
            const auto pawn = call.get<UObject*>("AICharacterBase");
            const auto anim = call.get<std::int32_t>(hook.param);
            const core::NetId id = pawn ? animated_id(*pawn) : core::k_no_entity;
            if (id != core::k_no_entity && anim)
            {
                m_outgoing.push(core::CustomerAnimMsg{id, hook.kind, *anim});
            }
        });
    }
}

void CustomerShare::routes(SyncRouter& router)
{
    router.on<core::CustomerSpawnMsg>(
        [this](SyncContext&, core::PlayerId, const core::CustomerSpawnMsg& m) { on_spawn(m); });
    router.on<core::CustomerGoneMsg>(
        [this](SyncContext&, core::PlayerId, const core::CustomerGoneMsg& m) { on_gone(m.id); });
    router.on<core::AiTransformsMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::AiTransformsMsg& m) { on_transforms(m, ctx.now); });
    router.on<core::AiSnapMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::AiSnapMsg& m) { on_snap(m, ctx.now); });
    router.on<core::CustomerAnimMsg>(
        [this](SyncContext&, core::PlayerId, const core::CustomerAnimMsg& m) { on_anim(m); });
    router.on<core::CustomerMontageMsg>(
        [this](SyncContext&, core::PlayerId, const core::CustomerMontageMsg& m) { on_montage(m); });
    router.on<core::CustomerTaskMsg>(
        [this](SyncContext&, core::PlayerId, const core::CustomerTaskMsg& m) { on_task(m); });
}

void CustomerShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_entities = &ctx.entities;
    m_show_cars = ctx.role == core::Role::Client && ctx.suppressed;
    m_running = true;
    check_paint_layout("customers"); // cars keep their own paint without it
    check_spawn_layout("customers");
    check_anim_layout("customers");
}

void CustomerShare::stop()
{
    m_running = false;
    m_scanned = false;
    m_show_cars = false;
    m_dead_seen = false;
    m_roster.clear();
    m_tasks.clear();
    m_task_reader.clear();
    m_arrivals.clear();
    m_actors.clear();
    m_by_id.clear();
    m_sent.clear();
    m_jumps.clear();
    m_seat_skip.clear();
    m_seat_follow.clear();
    m_outgoing.clear();
    m_replicas.clear();
}

void CustomerShare::dump_state(std::vector<std::string>& out, double) const
{
    out.push_back(std::format("customers: {} known, {} with a task, showing the host's: {}", m_roster.customers(),
                              m_tasks.snapshot().size(), m_show_cars ? "yes" : "no"));
    for (const auto& [id, spawn] : m_roster.all())
    {
        std::string line = std::format("customer {} {}", id, core::short_path(spawn.character_class));
        if (spawn.vehicle != core::k_no_entity)
        {
            line += std::format(", car {} {}", spawn.vehicle, core::short_path(spawn.vehicle_class));
        }
        if (m_role == core::Role::Client)
        {
            line += m_replicas.actor(id) ? ", replica shown" : ", no replica";
        }
        if (const auto* task = m_tasks.find(id))
        {
            line += std::format("; task {} at {}, served by player {}, result {}, fuel {:.1f}", task->task,
                                task->target, task->assistant, task->result, task->fuel);
        }
        out.push_back(std::move(line));
    }
}

void CustomerShare::tick(SyncContext& ctx)
{
    const double now = ctx.now;
    if (!m_running || m_role != core::Role::Host)
    {
        return;
    }
    if (!m_scanned)
    {
        m_scanned = true;
        scan_existing();
    }
    for (const auto& msg : m_outgoing)
    {
        ctx.out.broadcast(msg);
    }
    m_outgoing.clear();
    if (!m_check.waiting(now))
    {
        m_check.wait(now);
        drop_dead(ctx);
        add_late_cars(ctx);
    }
    if (!m_task_poll.waiting(now))
    {
        m_task_poll.wait(now);
        poll_tasks(ctx);
    }
    if (!m_send.waiting(now) && ctx.session.has_clients())
    {
        m_send.wait(now);
        send_transforms(ctx, now);
    }
    // The pose send looks at every actor anyway, so a destroyed one is dropped in the tick that finds it
    // and doesn't stand frozen on the clients until the next check.
    if (std::exchange(m_dead_seen, false))
    {
        drop_dead(ctx);
    }
}

void CustomerShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    for (const auto& spawn : m_roster.snapshot())
    {
        ctx.out.to_player(id, spawn);
    }
    m_sent.clear(); // parked customers and cars would otherwise wait for the keepalive
    poll_tasks(ctx);
    for (const auto& task : m_tasks.snapshot())
    {
        ctx.out.to_player(id, task);
    }
}

void CustomerShare::on_spawn(const core::CustomerSpawnMsg& spawn)
{
    if (!m_running)
    {
        return;
    }
    const core::CustomerSpawnMsg* known = m_roster.find(spawn.id);
    const bool late_car = known && known->vehicle == core::k_no_entity && spawn.vehicle != core::k_no_entity;
    m_roster.on_spawn(spawn);
    if (m_show_cars)
    {
        m_replicas.add(spawn);
    }
    if (late_car)
    {
        log_info(k_system, std::format("host customer {} came on foot but is in car {} ({}, setup {}) on the host; "
                                       "showing its car",
                                       spawn.id, spawn.vehicle, short_name(spawn.vehicle_class), spawn.vehicle_setup));
        return;
    }
    log_info(k_system, std::format("host customer {} ({}), {} live", spawn.id, short_name(spawn.character_class),
                                   m_roster.customers()));
}

void CustomerShare::on_gone(core::NetId id)
{
    if (m_running)
    {
        m_roster.on_gone(id);
        m_tasks.forget(id);
        m_seat_follow.forget(id);
        m_replicas.remove(id);
    }
}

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

void CustomerShare::on_montage(const core::CustomerMontageMsg& montage)
{
    if (m_show_cars)
    {
        m_replicas.play_montage(montage);
    }
}

UObject* CustomerShare::replica_car(core::NetId id) const
{
    const core::CustomerSpawnMsg* spawn = m_roster.find(id);
    return spawn && spawn->vehicle != core::k_no_entity ? m_replicas.car(spawn->vehicle) : nullptr;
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

void CustomerShare::on_task(const core::CustomerTaskMsg& task)
{
    if (!m_running)
    {
        return;
    }
    m_tasks.apply(task);
    trace(core::LogCat::Customers, k_system, "customer {}: {} ({}), station {}, served by player {}", task.id,
          task.task, core::stage_name(core::stage_of(task.task)), task.target, task.assistant);
}

void CustomerShare::on_anim(const core::CustomerAnimMsg& anim)
{
    if (m_show_cars)
    {
        m_replicas.play(anim);
    }
}

void CustomerShare::on_transforms(const core::AiTransformsMsg& msg, double now)
{
    if (m_show_cars)
    {
        // the host leaves out customers who sit still in a car that moves
        m_filled = msg;
        m_seat_follow.fill(m_filled, [this](core::NetId id) { return car_id_of(id); });
        m_replicas.push(m_filled, now);
    }
}

core::NetId CustomerShare::car_id_of(core::NetId customer) const
{
    const core::CustomerSpawnMsg* spawn = m_roster.find(customer);
    return spawn ? spawn->vehicle : core::k_no_entity;
}

void CustomerShare::on_snap(const core::AiSnapMsg& msg, double now)
{
    if (m_show_cars)
    {
        m_replicas.snap(msg, now);
    }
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

void CustomerShare::update(UWorld* world, UObject* pawn, double now)
{
    if (m_show_cars)
    {
        m_replicas.update(world, pawn, now);
    }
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
