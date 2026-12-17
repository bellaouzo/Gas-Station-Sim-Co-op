#include "RemoteCheckout.h"

#include "CashRegister.h"
#include "CheckoutLayout.h"
#include "core/protocol/ActionMessages.h"
#include "core/protocol/CustomerMessages.h"
#include "core/sync/ServeClaims.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"

#include <format>

namespace gsscoop::game
{
namespace
{

constexpr const char* k_task_result = "/Game/Blueprints/AICharacters/AIHumanBase_BP.AIHumanBase_BP_C:Task Result";

core::ActionDone serve_done(const core::ServeChange& change)
{
    if (!change.serving)
    {
        return {};
    }
    return [customer = change.customer](const core::ActionOutcome& outcome) {
        if (outcome.status != core::ActionStatus::Accepted)
        {
            log_warn("checkout", std::format("the host did not mark customer {} as served by you (status {}); "
                                             "the host or an employee may take it",
                                             customer, static_cast<int>(outcome.status)));
        }
    };
}

} // namespace

void RemoteCheckout::install(HookRegistry& hooks)
{
    m_client.install(hooks);
    m_fuel.install(hooks);
    m_host.install(hooks);
    // A replica must never pay locally. One handler for both, since only the first handler that blocks
    // a function sees the call.
    hooks.block(k_task_result, cash::k_system, [this](HookCall& call) {
        const bool checkout = m_client.on_task_result(call);
        const bool fuel = m_fuel.on_task_result(call);
        return checkout || fuel;
    });
    m_actions.handle(core::k_action_serve, [this](core::PlayerId from, core::NetId customer, auto args) {
        return m_host.on_serve(from, customer, args);
    });
}

void RemoteCheckout::routes(SyncRouter& router)
{
    router.on<core::CheckoutResultMsg>(
        [this](SyncContext&, core::PlayerId from, const core::CheckoutResultMsg& m) { m_host.on_result(from, m); });
    router.on<core::CheckoutBasketMsg>(
        [this](SyncContext&, core::PlayerId, const core::CheckoutBasketMsg& m) { m_client.on_basket(m); });
    router.on<core::CustomerTaskMsg>([this](SyncContext&, core::PlayerId, const core::CustomerTaskMsg& m) {
        m_client.on_task(m);
        m_fuel.on_task(m);
    });
    router.on<core::CustomerGoneMsg>(
        [this](SyncContext&, core::PlayerId, const core::CustomerGoneMsg& m) { on_customer_gone(m.id); }, true);
}

void RemoteCheckout::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = true;
    m_fuel.set_in_session(true);
    const bool registers = check_layout(cash::k_system, cash::k_register_layout);
    const bool pumps = check_layout(cash::k_system, cash::k_pump_layout);
    if (ctx.role == core::Role::Host)
    {
        // The host only reads registers, and a register field that didn't check out reads as empty.
        m_host.start(ctx.entities, m_customers, m_puppets);
    }
    else
    {
        if (registers)
        {
            m_client.start(ctx.entities, m_customers, m_items);
        }
        if (pumps)
        {
            m_fuel.start(ctx.entities, m_customers);
        }
    }
}

void RemoteCheckout::stop()
{
    m_running = false;
    m_fuel.set_in_session(false);
    m_client.stop();
    m_fuel.stop();
    m_host.stop();
}

void RemoteCheckout::detach()
{
    m_client.detach();
    m_fuel.detach();
    m_host.detach();
}

void RemoteCheckout::dump_state(std::vector<std::string>& out, double now) const
{
    if (m_role == core::Role::Host)
    {
        m_host.dump_state(out, now);
        return;
    }
    m_client.dump_state(out);
    m_fuel.dump_state(out);
}

void RemoteCheckout::tick(SyncContext& ctx)
{
    m_host.tick(ctx.now, ctx.out);
    m_client.tick(ctx.now, ctx.out);
    m_fuel.tick(ctx.now, ctx.out);
    auto changes = m_client.take_serve_changes();
    for (const auto& change : m_fuel.take_serve_changes())
    {
        changes.push_back(change);
    }
    for (const auto& change : changes)
    {
        m_actions.request(ctx, core::k_action_serve, change.customer,
                          core::encode_serve({change.station, change.serving}), serve_done(change));
    }
}

} // namespace gsscoop::game
