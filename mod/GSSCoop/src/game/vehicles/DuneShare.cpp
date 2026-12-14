#include "DuneShare.h"

#include "core/ScopedSet.h"
#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"

#include <format>
#include <optional>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using RC::Unreal::UObject;

constexpr const char* k_system = "vehicles";
const Prop<std::int32_t> k_stage{L"Stage"}; // ARuins

std::optional<int> stage_of(UObject* dune)
{
    const auto stage = k_stage.get(dune);
    return stage ? std::optional<int>(*stage) : std::nullopt;
}

} // namespace

void DuneShare::install(HookRegistry& hooks)
{
    // Digger_BP_C calls it from its bytecode when the bucket fills; nothing else changes a dune's stage.
    // Stage 0 destroys the dune inside the call, so its id is read before.
    hooks.on(
        "/Script/GSS2.Ruins:SetStageLevel", k_system, [this](HookCall& call) { digging(call.self()); },
        [this](HookCall& call) {
            if (const auto stage = call.get<std::int32_t>("NewStage"))
            {
                dug(call.self(), *stage);
            }
        });
}

void DuneShare::routes(SyncRouter& router)
{
    router.on<core::DuneStageMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::DuneStageMsg& m) { on_stage(ctx, from, m); });
}

void DuneShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_entities = &ctx.entities;
    m_running = true;
    if (ctx.role == core::Role::Host)
    {
        // World-placed dunes match by path; a storm's dunes by class at their spawner.
        ctx.entities.track_all_of(L"Ruins");
    }
}

void DuneShare::stop()
{
    m_running = false;
    m_entities = nullptr;
    m_outgoing.clear();
    m_missing_logged.clear();
    m_pending.clear();
    m_retry.reset();
    m_applying = false;
    m_digging = Digging{};
}

void DuneShare::digging(UObject* dune)
{
    m_digging = Digging{};
    if (!m_running || m_applying || !m_entities || !dune)
    {
        return;
    }
    m_digging = Digging{dune, m_entities->id_of(dune), narrow(dune->GetName())};
}

void DuneShare::dug(UObject* dune, int stage)
{
    const Digging before = std::exchange(m_digging, Digging{});
    if (!m_running || m_applying || !m_entities || !dune || stage < 0 || stage > core::k_max_dune_stage)
    {
        return;
    }
    const bool seen = before.dune == dune;
    const core::NetId id = seen ? before.id : m_entities->id_of(dune);
    if (id == core::k_no_entity)
    {
        log_info(k_system, std::format("{} was dug to stage {}, but the other players don't know this dune",
                                       seen ? before.name : narrow(dune->GetName()), stage));
        return;
    }
    log_info(k_system, std::format("dune {} dug to stage {} here", id, stage));
    m_outgoing.push_back(core::DuneStageMsg{id, stage});
}

void DuneShare::tick(SyncContext& ctx)
{
    m_entities = &ctx.entities;
    for (const auto& msg : m_outgoing)
    {
        if (ctx.role == core::Role::Host)
        {
            ctx.out.broadcast(msg);
        }
        else
        {
            ctx.out.to_host(msg);
        }
    }
    m_outgoing.clear();
    if (!m_pending.empty() && m_retry.due(ctx.now))
    {
        // apply() puts a still missing dune back in the list; one the host no longer has is dropped.
        for (const auto& [id, stage] : std::exchange(m_pending, {}))
        {
            if (ctx.entities.table().desc(id))
            {
                apply(id, stage);
            }
        }
    }
}

void DuneShare::on_stage(SyncContext& ctx, core::PlayerId from, const core::DuneStageMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const bool applied = apply(msg.dune, msg.stage);
    if (ctx.role == core::Role::Host)
    {
        log_info(k_system, std::format("player {} dug dune {} to stage {}{}", from, msg.dune, msg.stage,
                                       applied ? "" : "; this dune isn't here"));
        if (applied)
        {
            ctx.out.broadcast_except(from, msg, core::Channel::Reliable);
        }
    }
}

bool DuneShare::apply(core::NetId id, int stage)
{
    UObject* dune = m_entities ? m_entities->actor(id) : nullptr;
    if (!live_actor(dune))
    {
        if (m_missing_logged.insert(id).second)
        {
            log_info(k_system, std::format("dune {} isn't here yet; stage {} waits for it", id, stage));
        }
        m_pending[id] = stage;
        return false;
    }
    m_pending.erase(id);
    if (stage_of(dune) == stage)
    {
        return true;
    }
    FunctionCall set(dune, STR("SetStageLevel"));
    core::ScopedSet applying(m_applying, true);
    const bool ok = set.set<std::int32_t>("NewStage", stage) && set.invoke();
    applying.restore();
    if (!ok)
    {
        log_warn(k_system, std::format("could not set dune {} to stage {}", id, stage));
    }
    return ok;
}

void DuneShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    // A save keeps which dunes are gone, not how far one was dug, so the joiner gets every stage.
    int sent = 0;
    for (const core::NetId dune : ctx.entities.ids_of_class(STR("Ruins")))
    {
        UObject* actor = ctx.entities.actor(dune);
        if (!actor)
        {
            continue;
        }
        if (const auto stage = stage_of(actor); stage && *stage >= 0 && *stage <= core::k_max_dune_stage)
        {
            ctx.out.to_player(id, core::DuneStageMsg{dune, *stage});
            ++sent;
        }
    }
    log_info(k_system, std::format("sent {} dune stage(s) to player {}", sent, id));
}

} // namespace gsscoop::game
