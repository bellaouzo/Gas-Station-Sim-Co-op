#include "FuelTips.h"

#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "fuel";
// Native FinishFuelMiniGame calls it for the local player's fill only. The Blueprint just makes
// MAIN_NOTIFICATION_C with the amount and adds it to the viewport: no money, stats or chart.
constexpr const char* k_on_extra_money =
    "/Game/Blueprints/Buildings/FuelStation/FuelStation_Bp.FuelStation_Bp_C:OnExtraMoney";

} // namespace

void FuelTips::install(HookRegistry& hooks)
{
    hooks.post(k_on_extra_money, k_system, [this](HookCall& call) { on_tip(call); });
}

void FuelTips::routes(SyncRouter& router)
{
    router.on<core::FuelTipMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::FuelTipMsg& m) { on_message(ctx, from, m); });
}

void FuelTips::start(SyncContext& ctx)
{
    SyncSystem::start(ctx);
    m_entities = &ctx.entities;
    m_queue.clear();
}

void FuelTips::stop()
{
    SyncSystem::stop();
    m_entities = nullptr;
    m_queue.clear();
}

void FuelTips::on_tip(HookCall& call)
{
    if (!m_running || !m_entities || m_queue.replaying())
    {
        return;
    }
    const float amount = call.get<float>("ExtraMoney").value_or(0.f);
    const core::NetId station = m_entities->id_of(call.self());
    if (station == core::k_no_entity)
    {
        if (!m_logged_no_id)
        {
            m_logged_no_id = true;
            log_warn(k_system, "this player's tip was at a pump with no shared id; the others won't see it");
        }
        return;
    }
    if (m_queue.local(station, amount))
    {
        log_info(k_system,
                 std::format("this player got a ${:.2f} tip at pump {}; sending it to the others", amount, station));
    }
}

void FuelTips::tick(SyncContext& ctx)
{
    for (const core::FuelTipMsg& msg : m_queue.take_outgoing(ctx.session.local_id()))
    {
        if (ctx.role == core::Role::Host)
        {
            ctx.out.broadcast(msg);
        }
        else
        {
            ctx.out.to_host(msg);
        }
        ++m_sent;
    }
}

void FuelTips::on_message(SyncContext& ctx, core::PlayerId from, const core::FuelTipMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const core::TipRoute route = core::route_tip(ctx.role == core::Role::Host, ctx.session.local_id(), from, msg);
    if (!route.show)
    {
        return;
    }
    core::FuelTipMsg tip = msg;
    tip.sender = route.earner;
    if (route.relay)
    {
        ctx.out.broadcast_except(route.earner, tip, core::Channel::Reliable);
    }
    m_queue.incoming(tip);
}

void FuelTips::update(UWorld*, UObject*, double)
{
    for (const core::FuelTipMsg& tip : m_queue.take_incoming())
    {
        if (show(tip))
        {
            ++m_shown;
            log_info(k_system, core::tip_text(tip.sender, tip.station, tip.amount) + "; shown here");
        }
    }
}

bool FuelTips::show(const core::FuelTipMsg& tip)
{
    UObject* pump = m_entities ? m_entities->actor(tip.station) : nullptr;
    bool done = false;
    if (live_actor(pump))
    {
        FunctionCall call(pump, STR("OnExtraMoney"));
        const auto replaying = m_queue.replay();
        done = call.set<float>("ExtraMoney", tip.amount) && call.invoke();
    }
    if (!done && !m_logged_failure)
    {
        m_logged_failure = true;
        log_warn(k_system, core::tip_text(tip.sender, tip.station, tip.amount) + "; could not show it here");
    }
    return done;
}

std::string FuelTips::dump() const
{
    return m_sent == 0 && m_shown == 0 ? std::string{}
                                       : std::format("fuel tips: {} of this player's sent, {} shown", m_sent, m_shown);
}

} // namespace gsscoop::game
