#include "DennisShare.h"

#include "core/DumpText.h"
#include "core/protocol/CustomerMessages.h"
#include "core/sync/CustomerHit.h"
#include "DennisActors.h"
#include "game/customers/CustomerShare.h"
#include "game/customers/replicas/CustomerAnimState.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/PlayerActions.h"

#include <format>
#include <span>
#include <string_view>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "events";
// Both ways the game sends Dennis: the minute roll and the quest's ForceSpawnDenis delegate.
constexpr const char* k_spawn_paths[] = {
    "/Game/Blueprints/Events/Events/Event_Denis.Event_Denis_C:SpawnDenis",
    "/Game/Blueprints/Events/Events/Event_Denis.Event_Denis_C:ForceDenis",
};
constexpr const char* k_pawn_sound =
    "/Game/Blueprints/AICharacters/CrazyChilds/Customer_Denis.Customer_Denis_C:DenisSounds";
constexpr const char* k_anim_sound = "/Game/Assets/Characters/Teenager/Dennis_Animbp.Dennis_Animbp_C:PlaySound";
// Customer_Denis_C's BeginPlay laughs through this, straight from bytecode, so it can't be blocked.
constexpr const char* k_sound_2d = "/Script/Engine.GameplayStatics:SpawnSound2D";

bool called_by_dennis(UFunction* caller)
{
    UObject* owner = caller ? caller->GetOuterPrivate() : nullptr;
    return owner && owner->GetName() == std::wstring_view(STR("Customer_Denis_C"));
}

} // namespace

void DennisShare::install(HookRegistry& hooks)
{
    for (const char* path : k_spawn_paths)
    {
        hooks.block(path, k_system, [this](HookCall&) {
            if (m_running && m_show)
            {
                log_info(k_system, "this game's own Dennis was skipped; the host's is shown");
            }
            return m_running && m_show;
        });
        // Host: the pawn it spawned is found on the next tick, not at the next scan.
        hooks.post(path, k_system, [this](HookCall&) {
            if (m_running && m_role == core::Role::Host)
            {
                m_scan.reset();
            }
        });
    }
    hooks.post(k_pawn_sound, k_system, [this](HookCall& call) { on_sound_played(call, true); });
    hooks.post(k_anim_sound, k_system, [this](HookCall& call) { on_sound_played(call, false); });
    hooks.block(k_pawn_sound, k_system, [this](HookCall& call) { return own_sound(call, true); });
    hooks.block(k_anim_sound, k_system, [this](HookCall& call) { return own_sound(call, false); });
    hooks.post(k_sound_2d, k_system, [this](HookCall& call) { on_sound_2d(call); });
    install_client_hooks(hooks);
    m_actions.handle(core::k_action_hit_dennis, [this](core::PlayerId from, core::NetId id,
                                                       std::span<const std::uint8_t> args) {
        const auto damage = core::decode_hit(args);
        return damage ? on_hit(from, id, *damage) : core::ActionReply{core::ActionStatus::BadArgs, {}, std::nullopt};
    });
}

void DennisShare::routes(SyncRouter& router)
{
    router.on<core::DennisSpawnMsg>(
        [this](SyncContext&, core::PlayerId, const core::DennisSpawnMsg& m) { on_spawn(m); });
    router.on<core::DennisGoneMsg>(
        [this](SyncContext&, core::PlayerId, const core::DennisGoneMsg& m) { on_gone(m.id); });
    router.on<core::DennisSoundMsg>(
        [this](SyncContext&, core::PlayerId, const core::DennisSoundMsg& m) { on_sound(m); });
    router.on<core::AiTransformsMsg>([this](SyncContext& ctx, core::PlayerId, const core::AiTransformsMsg& m) {
        if (m_running && m_show)
        {
            m_replicas.push(m, ctx.now);
        }
    });
    router.on<core::CustomerMontageMsg>([this](SyncContext&, core::PlayerId, const core::CustomerMontageMsg& m) {
        if (m_running && m_show)
        {
            m_replicas.play_montage(m);
        }
    });
}

void DennisShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_show = ctx.role == core::Role::Client && ctx.suppressed;
}

void DennisShare::stop()
{
    m_running = false;
    m_show = false;
    m_roster.clear();
    m_pawns.clear();
    m_sent.clear();
    m_sounds.clear();
    m_replicas.clear(); // replicas go with the session; the game never saves a Dennis anyway
    m_gaits.clear();
    m_hits.clear();
    m_last_hit.clear();
    m_arrival = {};
    m_lines.clear();
    m_removed_own = 0;
}

void DennisShare::dump_state(std::vector<std::string>& out, double) const
{
    if (!m_running)
    {
        return;
    }
    out.push_back(std::format("Dennis: {} known, showing the host's: {}, own removed: {}", m_roster.size(),
                              m_show ? "yes" : "no", m_removed_own));
    for (const auto& [id, spawn] : m_roster.all())
    {
        std::string line = std::format("Dennis {} {}", id, core::short_path(spawn.pawn_class));
        if (m_role == core::Role::Client)
        {
            line += m_replicas.actor(id) ? ", replica shown" : ", no replica yet";
        }
        out.push_back(std::move(line));
    }
}

void DennisShare::tick(SyncContext& ctx)
{
    m_now = ctx.now;
    if (!m_running)
    {
        return;
    }
    if (m_role == core::Role::Client)
    {
        send_hits(ctx);
        return;
    }
    if (!m_scan.waiting(ctx.now))
    {
        m_scan.wait(ctx.now);
        drop_dead(ctx);
        scan(ctx);
    }
    for (const auto& sound : m_sounds)
    {
        ctx.out.broadcast(sound);
    }
    m_sounds.clear();
    if (!m_bomb.waiting(ctx.now))
    {
        m_bomb.wait(ctx.now);
        aim_bombs(ctx);
    }
    if (!m_send.waiting(ctx.now) && ctx.session.has_clients())
    {
        m_send.wait(ctx.now);
        send_poses(ctx, ctx.now);
    }
}

void DennisShare::scan(SyncContext& ctx)
{
    const std::vector<UObject*> pawns = dennis_pawns();
    std::vector<core::EntityHandle> found;
    found.reserve(pawns.size());
    for (UObject* pawn : pawns)
    {
        found.push_back(handle_of(pawn));
    }
    m_roster.seen(found);
    for (UObject* pawn : pawns)
    {
        if (m_customers.customer_id(pawn) != core::k_no_entity)
        {
            continue;
        }
        core::DennisSpawnMsg desc;
        desc.pawn_class = class_path(pawn);
        read_pose(pawn, desc.pos, desc.rot);
        const auto spawn = m_roster.add(handle_of(pawn), desc, [&ctx] { return ctx.entities.allocate_id(); });
        if (!spawn)
        {
            continue;
        }
        m_pawns[handle_of(pawn)] = FWeakObjectPtr(pawn);
        ctx.out.broadcast(*spawn);
        log_info(k_system,
                 std::format("Dennis {} came ({}), shown on clients", spawn->id, core::short_path(spawn->pawn_class)));
        if (auto laugh = m_arrival.take(ctx.now))
        {
            m_sounds.push_back({spawn->id, std::move(*laugh), true, true});
        }
    }
}

void DennisShare::drop_dead(SyncContext& ctx)
{
    std::vector<core::EntityHandle> dead;
    for (const auto& [handle, weak] : m_pawns)
    {
        if (!live_actor(weak.Get()))
        {
            dead.push_back(handle);
        }
    }
    for (const auto handle : dead)
    {
        m_pawns.erase(handle);
        if (const core::NetId id = m_roster.remove(handle); id != core::k_no_entity)
        {
            m_sent.erase(id);
            ctx.out.broadcast(core::DennisGoneMsg{id});
            log_info(k_system, std::format("Dennis {} left", id));
        }
    }
}

void DennisShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return;
    }
    for (const auto& [handle, weak] : m_pawns)
    {
        const core::DennisSpawnMsg* known = m_roster.find(m_roster.id_of(handle));
        UObject* pawn = weak.Get();
        if (known && pawn)
        {
            core::DennisSpawnMsg now = *known;
            read_pose(pawn, now.pos, now.rot);
            ctx.out.to_player(id, now);
        }
    }
    m_sent.clear();
}

void DennisShare::send_poses(SyncContext& ctx, double now)
{
    core::AiTransformsMsg msg;
    msg.seq = ++m_seq;
    msg.time = now;
    for (const auto& [handle, weak] : m_pawns)
    {
        UObject* pawn = weak.Get();
        const core::NetId id = m_roster.id_of(handle);
        if (!pawn || id == core::k_no_entity)
        {
            continue;
        }
        std::uint8_t flags = actor_hidden(pawn) ? core::k_pose_hidden : 0;
        flags |= static_cast<std::uint8_t>((read_movement_type(pawn) << core::k_pose_movement_shift) &
                                           core::k_pose_movement_mask);
        core::AiPose pose{id, {}, {}, flags};
        read_pose(pawn, pose.pos, pose.rot);
        SentPose& sent = m_sent[id];
        if (!sent.gate.due(now, 0.0, pose.pos, pose.rot))
        {
            if (sent.flags == flags)
            {
                continue;
            }
            sent.gate.mark_sent(now, pose.pos, pose.rot);
        }
        sent.flags = flags;
        msg.poses.push_back(pose);
    }
    if (!msg.poses.empty())
    {
        ctx.out.broadcast(msg, core::Channel::Unreliable);
    }
}

void DennisShare::on_sound_played(HookCall& call, bool on_pawn)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return;
    }
    UObject* pawn = sound_pawn(call.self(), on_pawn);
    const core::NetId id = pawn && !pending_kill(pawn) ? m_roster.id_of(handle_of(pawn)) : core::k_no_entity;
    UObject* sound = call.get<UObject*>("NewSound").value_or(nullptr);
    if (id == core::k_no_entity || !sound)
    {
        return;
    }
    core::DennisSoundMsg msg{id, narrow(sound->GetPathName()), call.get<bool>("CanInterrupt?").value_or(false),
                             on_pawn};
    if (msg.valid())
    {
        m_sounds.push_back(std::move(msg));
    }
}

void DennisShare::on_sound_2d(HookCall& call)
{
    if (!m_running || !called_by_dennis(call.caller()))
    {
        return;
    }
    UObject* component = call.result<UObject*>().value_or(nullptr);
    if (m_role == core::Role::Host)
    {
        UObject* sound = field_object(component, STR("Sound"));
        if (sound)
        {
            m_arrival.laughed(narrow(sound->GetPathName()), m_now);
        }
        return;
    }
    // A replica's BeginPlay laughs as the host's Dennis did when he came, which would replay it for a
    // replica made late. The host sends his arrival laugh as a line instead.
    if (m_spawning && component)
    {
        FunctionCall(component, STR("Stop")).invoke();
    }
}

UObject* DennisShare::host_pawn(core::NetId id) const
{
    for (const auto& [handle, weak] : m_pawns)
    {
        if (id != core::k_no_entity && m_roster.id_of(handle) == id)
        {
            return weak.Get();
        }
    }
    return nullptr;
}

core::ActionReply DennisShare::on_hit(core::PlayerId from, core::NetId id, float damage)
{
    UObject* pawn = m_running ? host_pawn(id) : nullptr;
    auto* statics = find_object_as<UObject>(STR("/Script/Engine.Default__GameplayStatics"));
    FunctionCall apply(statics, STR("ApplyDamage"));
    if (!pawn || !apply.set<UObject*>("DamagedActor", pawn) || !apply.set<float>("BaseDamage", damage) ||
        !apply.invoke())
    {
        log_info(k_system, std::format("player {} hit Dennis {}, who isn't here any more", from, id));
        return {core::ActionStatus::Denied, {}, std::nullopt};
    }
    log_info(k_system, std::format("player {} hit Dennis {} ({:.1f} damage)", from, id, damage));
    return {core::ActionStatus::Accepted, {}, std::nullopt};
}

} // namespace gsscoop::game
