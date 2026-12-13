#include "core/DumpText.h"
#include "core/ScopedSet.h"
#include "core/sync/CustomerHit.h"
#include "DennisActors.h"
#include "DennisShare.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"

#include <cstddef>
#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "events";
constexpr const char* k_any_damage =
    "/Game/Blueprints/AICharacters/CrazyChilds/Customer_Denis.Customer_Denis_C:ReceiveAnyDamage";
// Dennis throws a stink bomb at the local player when he stands close; the host decides that for its Dennis.
constexpr const char* k_throw_bomb =
    "/Game/Blueprints/AICharacters/CrazyChilds/Customer_Denis.Customer_Denis_C:TryThrowBomb";
constexpr std::size_t k_max_queued_hits = 8;

core::Pose pose_of(const core::DennisSpawnMsg& spawn)
{
    return core::Pose{spawn.pos, spawn.rot, {}};
}

} // namespace

void DennisShare::install_client_hooks(HookRegistry& hooks)
{
    hooks.block(k_throw_bomb, k_system, [this](HookCall& call) { return replica(call.self()); });
    hooks.block(k_any_damage, k_system, [this](HookCall& call) { return on_damage(call); });
}

bool DennisShare::replica(UObject* actor) const
{
    return m_running && m_show && actor && m_replicas.id_of(actor) != core::k_no_entity;
}

// A replica's montages run its own sound notifies too, and the host already sends those lines.
bool DennisShare::own_sound(HookCall& call, bool on_pawn) const
{
    return !m_voicing && replica(sound_pawn(call.self(), on_pawn));
}

void DennisShare::on_spawn(const core::DennisSpawnMsg& spawn)
{
    if (!m_running || !m_roster.on_spawn(spawn))
    {
        return;
    }
    log_info(k_system, std::format("host's Dennis {} ({}) arrived{}", spawn.id, core::short_path(spawn.pawn_class),
                                   m_show ? ", showing him" : ""));
    if (m_show)
    {
        m_replicas.add(spawn.id, spawn.pawn_class, pose_of(spawn));
    }
}

void DennisShare::on_gone(core::NetId id)
{
    if (!m_running || !m_roster.on_gone(id))
    {
        return;
    }
    m_replicas.remove(id);
    m_gaits.erase(id);
    m_last_hit.erase(id);
    m_lines.drop(id);
    log_info(k_system, std::format("host's Dennis {} left; replica removed", id));
}

void DennisShare::on_sound(const core::DennisSoundMsg& msg)
{
    if (!m_running || !m_show || !m_roster.find(msg.id))
    {
        return;
    }
    if (UObject* actor = m_replicas.actor(msg.id))
    {
        play(actor, msg);
    }
    else
    {
        m_lines.hold(msg, m_now);
    }
}

void DennisShare::play(UObject* actor, const core::DennisSoundMsg& msg)
{
    core::ScopedSet voicing(m_voicing, true);
    const bool played = play_dennis_sound(actor, msg.sound, msg.interrupt, msg.on_pawn);
    voicing.restore();
    if (!played)
    {
        log_verbose(k_system, std::format("can't play Dennis's sound {}", msg.sound));
    }
}

void DennisShare::play_held(double now)
{
    if (m_lines.size() == 0)
    {
        return;
    }
    for (const auto& [id, spawn] : m_roster.all())
    {
        if (UObject* actor = m_replicas.actor(id))
        {
            for (const core::DennisSoundMsg& msg : m_lines.take(id, now))
            {
                play(actor, msg);
            }
        }
    }
}

bool DennisShare::on_damage(HookCall& call)
{
    if (!replica(call.self()))
    {
        return false;
    }
    const core::NetId id = m_replicas.id_of(call.self());
    const float damage = call.get<float>("Damage").value_or(0.f);
    double& last = m_last_hit.try_emplace(id, -1.0e9).first->second;
    if (damage > 0.f && damage <= core::k_max_hit_damage && m_now - last >= core::k_hit_cooldown &&
        m_hits.size() < k_max_queued_hits)
    {
        last = m_now;
        m_hits.push_back({id, damage});
        log_info(k_system, std::format("hit Dennis {} ({:.1f} damage); the host's Dennis reacts", id, damage));
    }
    return true;
}

void DennisShare::send_hits(SyncContext& ctx)
{
    for (const Hit& hit : m_hits)
    {
        m_actions.request(ctx, core::k_action_hit_dennis, hit.id, core::encode_hit(hit.damage),
                          [hit](const core::ActionOutcome& outcome) {
                              if (outcome.status != core::ActionStatus::Accepted)
                              {
                                  log_info(k_system, std::format("the host didn't take the hit on Dennis {} "
                                                                 "(status {})",
                                                                 hit.id, static_cast<int>(outcome.status)));
                              }
                          });
    }
    m_hits.clear();
}

void DennisShare::update(UWorld* world, UObject*, double now)
{
    if (!m_running || !m_show)
    {
        return;
    }
    int spawn_budget = 1;
    {
        core::ScopedSet spawning(m_spawning, true);
        m_replicas.update(world, now, m_no_cars, spawn_budget);
    }
    play_held(now);
    animate(now);
    if (!m_sweep.waiting(now))
    {
        m_sweep.wait(now);
        remove_own();
    }
}

void DennisShare::animate(double now)
{
    for (const auto& [id, spawn] : m_roster.all())
    {
        UObject* actor = m_replicas.actor(id);
        if (!actor)
        {
            m_gaits[id].reset();
            continue;
        }
        const float speed = ground_speed(actor);
        if (!write_gait(actor, speed, m_gaits[id].update(speed, now)) && !m_anim_warned)
        {
            m_anim_warned = true;
            log_warn(k_system, "Dennis_Animbp_C has no Speed or AiMovementState; the replica won't walk");
        }
    }
}

// The game never saves Dennis, and a client's own sending is blocked, so this only catches one that
// started before the session did.
void DennisShare::remove_own()
{
    for (UObject* pawn : dennis_pawns())
    {
        if (m_replicas.id_of(pawn) != core::k_no_entity || !has_controller(pawn))
        {
            continue;
        }
        FunctionCall(pawn, STR("DestroySelf")).invoke();
        ++m_removed_own;
        log_info(k_system, "removed this game's own Dennis; the host's is shown");
    }
}

} // namespace gsscoop::game
