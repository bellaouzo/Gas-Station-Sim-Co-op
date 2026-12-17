#include "ElvisShare.h"

#include "core/DumpText.h"
#include "core/protocol/CustomerMessages.h"
#include "core/ScopedSet.h"
#include "DennisActors.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/ReplicaSpawn.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "events";
constexpr const char* k_appear = "/Game/Blueprints/AICharacters/ElvisNew.ElvisNew_C:MakeElvisAppear";

std::vector<UObject*> elvis_pawns()
{
    std::vector<UObject*> found;
    find_all_of(STR("ElvisNew_C"), found);
    std::erase_if(found, [](UObject* pawn) { return !live_actor(pawn); });
    return found;
}

core::Pose pose_of(const core::ElvisSpawnMsg& spawn)
{
    return core::Pose{spawn.pos, spawn.rot, {}};
}

} // namespace

void ElvisShare::install(HookRegistry& hooks)
{
    hooks.block(k_appear, k_system, [this](HookCall& call) { return on_appear(call); });
}

void ElvisShare::routes(SyncRouter& router)
{
    router.on<core::ElvisSpawnMsg>([this](SyncContext&, core::PlayerId, const core::ElvisSpawnMsg& m) { on_spawn(m); });
    router.on<core::ElvisGoneMsg>([this](SyncContext&, core::PlayerId, const core::ElvisGoneMsg& m) { on_gone(m.id); });
    router.on<core::AiTransformsMsg>([this](SyncContext& ctx, core::PlayerId, const core::AiTransformsMsg& m) {
        if (m_running && m_show)
        {
            m_replicas.push(m, ctx.now);
        }
    });
}

void ElvisShare::start(SyncContext& ctx)
{
    stop();
    SyncSystem::start(ctx);
    m_show = ctx.role == core::Role::Client && ctx.suppressed;
}

void ElvisShare::stop()
{
    m_running = false;
    m_show = false;
    m_roster.clear();
    m_pawns.clear();
    m_sent.clear();
    m_leaving.clear();
    m_replicas.clear(); // the game never saves Elvis either
    for (auto& [id, weak] : m_fading)
    {
        destroy_actor(weak);
    }
    m_fading.clear();
    m_fades.clear();
    m_removed_own = 0;
}

void ElvisShare::dump_state(std::vector<std::string>& out, double) const
{
    if (!m_running)
    {
        return;
    }
    out.push_back(std::format("Elvis: {} known, showing the host's: {}, fading: {}, own removed: {}", m_roster.size(),
                              m_show ? "yes" : "no", m_fades.size(), m_removed_own));
    for (const auto& [id, spawn] : m_roster.all())
    {
        std::string line = std::format("Elvis {} {}", id, core::short_path(spawn.pawn_class));
        if (m_role == core::Role::Client)
        {
            line += m_replicas.actor(id) ? ", replica shown" : ", no replica yet";
        }
        out.push_back(std::move(line));
    }
}

// Host: he fades out at the end of his walk and is destroyed a second later; clients fade with him.
// Client: a replica's own walk is skipped (core::skip_elvis_appear).
bool ElvisShare::on_appear(HookCall& call)
{
    if (!m_running)
    {
        return false;
    }
    const bool appear = call.get<bool>("bAppear").value_or(true);
    if (m_role == core::Role::Client)
    {
        return core::skip_elvis_appear(m_show, m_replicas.id_of(call.self()) != core::k_no_entity, appear, m_host_fade);
    }
    const core::EntityHandle handle = handle_of(call.self());
    if (appear || m_roster.id_of(handle) == core::k_no_entity)
    {
        if (appear)
        {
            m_scan.reset(); // he is announced on the next tick
        }
        return false;
    }
    const core::NetId id = m_roster.remove(handle);
    m_pawns.erase(handle);
    m_sent.erase(id);
    m_leaving.push_back(id);
    log_info(k_system, std::format("Elvis {} is fading out", id));
    return false;
}

void ElvisShare::tick(SyncContext& ctx)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return;
    }
    for (const core::NetId id : m_leaving)
    {
        ctx.out.broadcast(core::ElvisGoneMsg{id});
    }
    m_leaving.clear();
    if (!m_scan.waiting(ctx.now))
    {
        m_scan.wait(ctx.now);
        drop_dead(ctx);
        scan(ctx);
    }
    if (!m_send.waiting(ctx.now) && ctx.session.has_clients())
    {
        m_send.wait(ctx.now);
        send_poses(ctx, ctx.now);
    }
}

void ElvisShare::scan(SyncContext& ctx)
{
    const std::vector<UObject*> pawns = elvis_pawns();
    std::vector<core::EntityHandle> found;
    found.reserve(pawns.size());
    for (UObject* pawn : pawns)
    {
        found.push_back(handle_of(pawn));
    }
    m_roster.seen(found);
    for (UObject* pawn : pawns)
    {
        core::ElvisSpawnMsg desc;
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
                 std::format("Elvis {} came ({}), shown on clients", spawn->id, core::short_path(spawn->pawn_class)));
    }
}

void ElvisShare::drop_dead(SyncContext& ctx)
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
            ctx.out.broadcast(core::ElvisGoneMsg{id});
            log_info(k_system, std::format("Elvis {} left", id));
        }
    }
}

void ElvisShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running || m_role != core::Role::Host)
    {
        return;
    }
    for (const auto& [handle, weak] : m_pawns)
    {
        const core::ElvisSpawnMsg* known = m_roster.find(m_roster.id_of(handle));
        UObject* pawn = weak.Get();
        if (known && pawn)
        {
            core::ElvisSpawnMsg now = *known;
            read_pose(pawn, now.pos, now.rot);
            ctx.out.to_player(id, now);
        }
    }
    m_sent.clear();
}

void ElvisShare::send_poses(SyncContext& ctx, double now)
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
        core::AiPose pose{id, {}, {}, 0};
        read_pose(pawn, pose.pos, pose.rot);
        if (m_sent[id].due(now, 0.0, pose.pos, pose.rot))
        {
            msg.poses.push_back(pose);
        }
    }
    if (!msg.poses.empty())
    {
        ctx.out.broadcast(msg, core::Channel::Unreliable);
    }
}

void ElvisShare::on_spawn(const core::ElvisSpawnMsg& spawn)
{
    if (!m_running || !m_roster.on_spawn(spawn))
    {
        return;
    }
    if (!m_show)
    {
        log_info(k_system, std::format("host's Elvis {} came", spawn.id));
        return;
    }
    log_info(k_system, std::format("host's Elvis {} came; this game's own event is kept from spawning one", spawn.id));
    m_replicas.add(spawn.id, spawn.pawn_class, pose_of(spawn));
}

void ElvisShare::on_gone(core::NetId id)
{
    if (!m_running || !m_roster.on_gone(id))
    {
        return;
    }
    bool faded = false;
    if (UObject* actor = m_replicas.actor(id))
    {
        core::ScopedSet host_fade(m_host_fade, true);
        FunctionCall fade(actor, STR("MakeElvisAppear"));
        faded = fade.set<bool>("bAppear", false) && fade.invoke();
    }
    if (!faded)
    {
        m_replicas.remove(id);
        log_info(k_system, std::format("host's Elvis {} left; replica removed", id));
        return;
    }
    m_fading[id] = FWeakObjectPtr(m_replicas.release(id));
    m_fades.start(id, m_now);
    log_info(k_system, std::format("host's Elvis {} left; the replica fades out", id));
}

void ElvisShare::end_fades(double now)
{
    for (auto it = m_fading.begin(); it != m_fading.end();)
    {
        if (!it->second.Get())
        {
            m_fades.done(it->first);
            it = m_fading.erase(it);
        }
        else
        {
            ++it;
        }
    }
    for (const core::NetId id : m_fades.overdue(now))
    {
        if (const auto it = m_fading.find(id); it != m_fading.end())
        {
            destroy_actor(it->second);
            m_fading.erase(it);
        }
    }
}

void ElvisShare::update(UWorld* world, UObject*, double now)
{
    if (!m_running || !m_show)
    {
        return;
    }
    m_now = now;
    int spawn_budget = 1;
    m_replicas.update(world, now, m_no_cars, spawn_budget);
    end_fades(now);
    if (!m_sweep.waiting(now))
    {
        m_sweep.wait(now);
        remove_own();
    }
}

// The client's event is skipped, so this only catches an Elvis that came before the session started.
void ElvisShare::remove_own()
{
    for (UObject* pawn : elvis_pawns())
    {
        if (m_replicas.id_of(pawn) != core::k_no_entity || !has_controller(pawn))
        {
            continue;
        }
        FunctionCall(pawn, STR("K2_DestroyActor")).invoke();
        ++m_removed_own;
        log_info(k_system, "removed this game's own Elvis; the host's is shown");
    }
}

} // namespace gsscoop::game
