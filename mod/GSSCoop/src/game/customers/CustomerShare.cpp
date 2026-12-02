#include "CustomerShare.h"

#include "game/customers/replicas/CarPaint.h"
#include "game/customers/replicas/CustomerAnimState.h"
#include "CustomerTaskRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "core/Version.h"

#include <Unreal/AActor.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <cstdint>
#include <format>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "customers";
constexpr double k_check_interval = 0.5;
constexpr double k_task_poll_interval = 0.2;
// Fires twice per customer, once the pawn, its car and its first task exist (customers.md, Spawn).
constexpr const char* k_start_ai = "/Game/Blueprints/AI/Humans/AI_Human.AI_Human_C:StartAI";

// The customer animation Blueprints' handlers for one-off animations, and the argument each takes.
struct AnimHook
{
    const char* path;
    core::CustomerAnimKind kind;
    const char* param;
};
constexpr AnimHook k_anim_hooks[] = {
    {"/Game/Assets/Characters/NewBaseMesh/Female/NPC_NBM_Female_AnimBp.NPC_NBM_Female_AnimBp_C:OnStartActionAnim_Event_0",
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

bool actor_hidden(UObject* actor)
{
    static FBoolProperty* hidden = nullptr;
    if (!hidden)
    {
        hidden = static_cast<FBoolProperty*>(actor->GetPropertyByNameInChain(STR("bHidden")));
    }
    return hidden && hidden->GetPropertyValueInContainer(actor);
}

bool live_actor(UObject* obj)
{
    return obj && !obj->IsUnreachable() && !obj->HasAnyFlags(RF_ClassDefaultObject) && obj->IsA<AActor>();
}

core::EntityHandle handle_of(UObject* obj)
{
    return obj ? reinterpret_cast<std::uintptr_t>(obj) : 0;
}

UObject* actor_field(UObject* obj, const TCHAR* name)
{
    auto** p = obj->GetValuePtrByPropertyNameInChain<UObject*>(name);
    return p && live_actor(*p) ? *p : nullptr;
}

// Employees share the customers' Blueprint base and may share their controller.
bool is_employee(UObject* pawn)
{
    for (UClass* cls = pawn->GetClassPrivate(); cls; cls = cls->GetSuperClass())
    {
        if (cls->GetName() == STR("Employee_Base_C"))
        {
            return true;
        }
    }
    return false;
}

// The customer behind an AI controller, or null for anything else.
UObject* customer_of(UObject* controller)
{
    if (!controller || controller->IsUnreachable() || controller->HasAnyFlags(RF_ClassDefaultObject))
    {
        return nullptr;
    }
    UObject* pawn = actor_field(controller, STR("Pawn"));
    return pawn && !is_employee(pawn) ? pawn : nullptr;
}

std::string class_path(UObject* obj)
{
    auto* cls = obj->GetClassPrivate();
    return cls ? narrow(cls->GetPathName()) : std::string{};
}

std::string short_name(const std::string& path)
{
    const auto dot = path.rfind('.');
    return dot == std::string::npos ? path : path.substr(dot + 1);
}

void read_pose(UObject* obj, core::Vec3& pos, core::Rot3& rot)
{
    auto* actor = static_cast<AActor*>(obj);
    const auto l = actor->K2_GetActorLocation();
    const auto r = actor->K2_GetActorRotation();
    pos = {static_cast<float>(l.X()), static_cast<float>(l.Y()), static_cast<float>(l.Z())};
    rot = {static_cast<float>(r.GetPitch()), static_cast<float>(r.GetYaw()), static_cast<float>(r.GetRoll())};
}

} // namespace

void CustomerShare::install(HookRegistry& hooks)
{
    hooks.post(k_start_ai, k_system, [this](HookCall& call) {
        if (m_running && m_role == core::Role::Host)
        {
            track(call.self());
        }
    });
    hooks.post(k_play_montage_node, k_system, [this](HookCall& call) {
        on_montage_started(call.get<UObject*>("InSkeletalMeshComponent").value_or(nullptr),
                           call.get<UObject*>("MontageToPlay").value_or(nullptr),
                           call.get<float>("PlayRate").value_or(1.f), call.get<float>("StartingPosition").value_or(0.f));
    });
    hooks.post(k_montage_play, k_system, [this](HookCall& call) {
        UObject* instance = call.self();
        on_montage_started(instance ? instance->GetOuterPrivate() : nullptr,
                           call.get<UObject*>("MontageToPlay").value_or(nullptr),
                           call.get<float>("InPlayRate").value_or(1.f),
                           call.get<float>("InTimeToStartMontageAt").value_or(0.f));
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
            const core::NetId id = pawn ? m_roster.id_of(handle_of(*pawn)) : core::k_no_entity;
            if (id != core::k_no_entity && anim)
            {
                m_outgoing.push_back(core::CustomerAnimMsg{id, hook.kind, *anim});
            }
        });
    }
}

void CustomerShare::start(core::Role role, EntityRegistry& entities, bool show_cars)
{
    stop();
    m_role = role;
    m_entities = &entities;
    m_show_cars = role == core::Role::Client && show_cars;
    m_running = true;
}

void CustomerShare::stop()
{
    m_running = false;
    m_scanned = false;
    m_show_cars = false;
    m_cleared = false;
    m_roster.clear();
    m_tasks.clear();
    m_actors.clear();
    m_outgoing.clear();
    m_cars.clear();
    m_walkers.clear();
}

void CustomerShare::tick(core::Session& session, double now)
{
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
        session.broadcast(msg);
    }
    m_outgoing.clear();
    if (now >= m_next_check)
    {
        m_next_check = now + k_check_interval;
        drop_dead(session);
    }
    if (now >= m_next_task_poll)
    {
        m_next_task_poll = now + k_task_poll_interval;
        poll_tasks(session);
    }
    if (now >= m_next_send)
    {
        m_next_send = now + core::k_send_interval;
        send_transforms(session, now);
    }
}

void CustomerShare::on_join(core::Session& session, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    for (const auto& spawn : m_roster.snapshot())
    {
        session.send_to_player(id, spawn);
    }
    for (const auto& task : m_tasks.snapshot())
    {
        session.send_to_player(id, task);
    }
}

void CustomerShare::on_spawn(const core::CustomerSpawnMsg& spawn)
{
    if (!m_running)
    {
        return;
    }
    m_roster.on_spawn(spawn);
    if (m_show_cars && spawn.vehicle != core::k_no_entity)
    {
        m_cars.add(spawn);
        m_walkers.add(spawn);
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
        m_cars.remove(id);
        m_walkers.remove(id);
    }
}

void CustomerShare::on_montage_started(UObject* mesh, UObject* montage, float rate, float start)
{
    if (!m_running || m_role != core::Role::Host || !mesh || !montage)
    {
        return;
    }
    UObject* owner = mesh->GetOuterPrivate();
    const core::NetId id = owner ? m_roster.id_of(handle_of(owner)) : core::k_no_entity;
    if (id != core::k_no_entity)  // a customer, or its car (the door opening)
    {
        auto msg = describe_montage(id, mesh, montage, rate, start);
        if (m_montages_seen.insert(msg.montage).second)
        {
            log_info(k_system, std::format("customer montage {} on {} sent to clients", msg.montage, msg.mesh));
        }
        m_outgoing.push_back(std::move(msg));
    }
}

void CustomerShare::on_montage(const core::CustomerMontageMsg& montage)
{
    if (!m_show_cars)
    {
        return;
    }
    if (UObject* car = m_cars.actor(montage.id))
    {
        play_montage(car, montage);
        return;
    }
    m_walkers.play_montage(montage);
}

UObject* CustomerShare::host_customer(core::NetId id) const
{
    for (const auto& [handle, weak] : m_actors)
    {
        if (id != core::k_no_entity && m_roster.id_of(handle) == id && m_roster.find(id))
        {
            return weak.Get();
        }
    }
    return nullptr;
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
    log_verbose(k_system, std::format("customer {}: {} ({}), station {}, served by player {}", task.id, task.task,
                                      core::stage_name(core::stage_of(task.task)), task.target, task.assistant));
}

void CustomerShare::on_anim(const core::CustomerAnimMsg& anim)
{
    if (m_show_cars)
    {
        m_walkers.play(anim);
    }
}

void CustomerShare::on_transforms(const core::AiTransformsMsg& msg, double now)
{
    if (m_show_cars)
    {
        m_cars.push(msg, now);
        m_walkers.push(msg, now);
    }
}

void CustomerShare::update(UWorld* world, double now)
{
    if (!m_show_cars)
    {
        return;
    }
    if (!m_cleared)
    {
        m_cleared = true;
        remove_local_customers();
    }
    m_cars.update(world, now);
    m_walkers.update(world, now, m_cars);
}

// The customers this game loaded or spawned itself would sit exactly under the host's replicas
// (both games load the same save), so they go. New ones are already skipped by ClientAuthority.
void CustomerShare::remove_local_customers()
{
    std::vector<UObject*> controllers;
    UObjectGlobals::FindAllOf(STR("AI_Human_C"), controllers);
    std::size_t removed = 0;
    for (UObject* controller : controllers)
    {
        UObject* pawn = customer_of(controller);
        if (!pawn)
        {
            continue;
        }
        UObject* vehicle = actor_field(pawn, STR("Vehicle"));
        const FWeakObjectPtr car(vehicle);
        FunctionCall(pawn, STR("DestroySelf")).invoke();  // the game's own despawn, which ends its tasks
        if (auto* left = static_cast<AActor*>(car.Get()))
        {
            left->K2_DestroyActor();
        }
        ++removed;
    }
    log_info(k_system, std::format("removed {} of this game's own customers; the host's are shown instead", removed));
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
                m_outgoing.push_back(core::CustomerGoneMsg{gone});
            }
        }
    }

    core::CustomerSpawnMsg spawn;
    spawn.character_class = class_path(pawn);
    read_pose(pawn, spawn.pos, spawn.rot);
    if (vehicle)
    {
        spawn.vehicle_class = class_path(vehicle);
        read_pose(vehicle, spawn.vehicle_pos, spawn.vehicle_rot);
        read_paint(vehicle, spawn);
    }
    const auto msg =
        m_roster.add(handle_of(pawn), handle_of(vehicle), spawn, [this] { return m_entities->allocate_id(); });
    if (!msg)
    {
        return;  // StartAI's second call, or a customer the start-up scan already found
    }
    m_actors[handle_of(pawn)] = FWeakObjectPtr(pawn);
    if (vehicle)
    {
        m_actors[handle_of(vehicle)] = FWeakObjectPtr(vehicle);
    }
    m_outgoing.push_back(*msg);
    log_info(k_system, std::format("customer {} spawned: {}{}", msg->id, short_name(msg->character_class),
                                   vehicle ? std::format(" in car {} ({}, {} paint values)", msg->vehicle, short_name(msg->vehicle_class),
                                                         msg->paint_colors.size() + msg->paint_scalars.size())
                                           : std::string(" on foot")));
}

void CustomerShare::scan_existing()
{
    std::vector<UObject*> controllers;
    UObjectGlobals::FindAllOf(STR("AI_Human_C"), controllers);
    for (UObject* controller : controllers)
    {
        if (controller && !controller->HasAnyFlags(RF_ClassDefaultObject))
        {
            track(controller);
        }
    }
    log_info(k_system, std::format("{} customers already on the map", m_roster.customers()));
}

void CustomerShare::drop_dead(core::Session& session)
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
            m_tasks.forget(id);
            session.broadcast(core::CustomerGoneMsg{id});
            log_verbose(k_system, std::format("{} gone, {} customers left", id, m_roster.customers()));
        }
    }
}

void CustomerShare::send_transforms(core::Session& session, double now)
{
    core::AiTransformsMsg msg;
    msg.seq = ++m_seq;
    msg.time = now;
    for (const auto& [handle, weak] : m_actors)
    {
        UObject* actor = weak.Get();
        const core::NetId id = m_roster.id_of(handle);
        if (actor && id != core::k_no_entity && msg.poses.size() < 255)
        {
            std::uint8_t flags = actor_hidden(actor) ? core::k_pose_hidden : 0;
            if (m_roster.find(id))
            {
                // customers only, not cars
                flags |= (attached_to_car(actor) ? core::k_pose_in_vehicle : 0) | read_anim_flags(actor);
                flags |= static_cast<std::uint8_t>((read_movement_type(actor) << core::k_pose_movement_shift) &
                                                   core::k_pose_movement_mask);
            }
            core::AiPose pose{id, {}, {}, flags};
            read_pose(actor, pose.pos, pose.rot);
            msg.poses.push_back(pose);
        }
    }
    if (!msg.poses.empty())
    {
        session.broadcast_unreliable(msg);
    }
}

// Polled rather than hooked: the task functions are natives the game also calls from C++.
void CustomerShare::poll_tasks(core::Session& session)
{
    for (const auto& [handle, weak] : m_actors)
    {
        const core::NetId id = m_roster.id_of(handle);
        UObject* pawn = weak.Get();
        if (!pawn || !m_roster.find(id))
        {
            continue;  // gone, or a car
        }
        const auto task = read_task(pawn, id, *m_entities);
        if (!m_tasks.observe(task))
        {
            continue;
        }
        session.broadcast(task);
        log_verbose(k_system, std::format("customer {}: {} ({}), target {} (station {}), served by player {}", id,
                                          task.task, core::stage_name(core::stage_of(task.task)), target_name(pawn),
                                          task.target, task.assistant));
    }
}

} // namespace gsscoop::game
