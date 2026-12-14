#include "MoneyShare.h"

#include "core/protocol/MoneyMessages.h"
#include "game/engine/Log.h"

#include <cmath>
#include <format>
#include <utility>

namespace gsscoop::game
{

void MoneyShare::routes(SyncRouter& router)
{
    router.on<core::MoneyDeltaMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::MoneyDeltaMsg& m) { on_delta(ctx, from, m); });
    router.on<core::MoneyStateMsg>(
        [this](SyncContext& ctx, core::PlayerId, const core::MoneyStateMsg& m) { on_state(ctx, m); });
}

void MoneyShare::start(SyncContext& ctx)
{
    m_role = ctx.role;
    m_running = true;
    m_sync.reset();
    m_echo.reset();
    m_unreadable = false;
    m_first_state = true;
    m_mismatch_warned = false;
    m_watching = false;
    m_poll.reset();
}

void MoneyShare::stop()
{
    m_running = false;
    m_sync.reset();
}

void MoneyShare::tick(SyncContext& ctx)
{
    const double now = ctx.now;
    if (!m_running || !core::watch_wallet(m_role == core::Role::Host, ctx.session.active()) || !m_poll.due(now))
    {
        return;
    }
    const auto local = m_wallet.read(now);
    if (!local)
    {
        return;
    }
    if (!std::exchange(m_watching, true))
    {
        log_info("money", std::format("watching the wallet: {:.2f}", *local));
    }
    if (m_sync.held() && !m_echo.waiting(now))
    {
        const float held = *m_sync.take_held();
        if (std::exchange(m_unreadable, false))
        {
            log_info("money", std::format("wallet readable again, applying the host's {:.2f}", held));
        }
        apply_state(ctx, held, *local, now);
        return;
    }
    const auto delta = m_sync.observe(*local);
    if (!delta)
    {
        return;
    }
    if (m_role == core::Role::Host)
    {
        ctx.out.broadcast(core::MoneyStateMsg{*local, core::k_no_player, 0});
    }
    else
    {
        send_delta(ctx, *delta);
        log_verbose("money", std::format("sent local change {:+.2f}", *delta));
    }
}

void MoneyShare::send_delta(SyncContext& ctx, float delta)
{
    const std::uint32_t seq = m_seq.next();
    ctx.out.to_host(core::MoneyDeltaMsg{delta, seq});
    m_echo.sent(seq, ctx.now);
}

void MoneyShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (m_running)
    {
        if (const auto local = m_wallet.read(ctx.now))
        {
            ctx.out.to_player(id, core::MoneyStateMsg{*local, core::k_no_player, 0});
        }
    }
}

void MoneyShare::before_replay(SyncContext& ctx)
{
    m_replay_base.reset();
    if (!m_running || m_role != core::Role::Client || !core::watch_wallet(false, ctx.session.active()))
    {
        return;
    }
    const auto local = m_wallet.read(ctx.now);
    if (!local)
    {
        return;
    }
    if (const auto pending = m_sync.observe(*local))
    {
        send_delta(ctx, *pending);
    }
    m_replay_base = *local;
}

void MoneyShare::after_replay(SyncContext& ctx)
{
    const auto base = std::exchange(m_replay_base, std::nullopt);
    const auto local = base ? m_wallet.read(ctx.now) : std::nullopt;
    if (!local)
    {
        return;
    }
    if (std::fabs(*local - *base) >= core::MoneySync::k_epsilon)
    {
        m_wallet.add(*base - *local, ctx.now);
        log_info("money", std::format("took back {:+.2f} a quest catch-up changed here; the host's wallet has it",
                                      *local - *base));
    }
    m_sync.set_known(m_wallet.read(ctx.now).value_or(*base));
}

void MoneyShare::on_delta(SyncContext& ctx, core::PlayerId from, const core::MoneyDeltaMsg& msg)
{
    const double now = ctx.now;
    const float delta = msg.delta;
    if (!m_running || !core::plausible_money_delta(delta))
    {
        return;
    }
    // A failed SubtractMoney (not enough money) leaves the wallet as it was; broadcasting the real
    // balance either way puts the client back in line.
    m_wallet.add(delta, now);
    if (const auto actual = m_wallet.read(now))
    {
        m_sync.set_known(*actual);
        ctx.out.broadcast(core::MoneyStateMsg{*actual, from, msg.seq});
        log_verbose("money",
                    std::format("player {} {:+.2f} (change {}), shared balance {:.2f}", from, delta, msg.seq, *actual));
    }
}

void MoneyShare::on_state(SyncContext& ctx, const core::MoneyStateMsg& msg)
{
    const double now = ctx.now;
    const float balance = msg.balance;
    if (!m_running)
    {
        return;
    }
    m_echo.heard(core::answered_here(ctx.session.local_id(), msg.by, msg.seq));
    const auto local = m_wallet.read(now);
    if (!local)
    {
        if (!std::exchange(m_unreadable, true))
        {
            log_info("money", std::format("can't read the wallet yet, holding the host's {:.2f}", balance));
        }
        m_sync.hold(balance);
        return;
    }
    m_unreadable = false;
    m_sync.take_held(); // this one is newer
    apply_state(ctx, balance, *local, now);
}

void MoneyShare::apply_state(SyncContext& ctx, float balance, float local, double now)
{
    // Report a change made since the last tick before overwriting it, or it would be lost.
    if (const auto pending = m_sync.observe(local))
    {
        send_delta(ctx, *pending);
    }
    // The host sent this balance before it answered the newest change made here. Applying it would put the
    // wallet back for a moment, so it waits for that answer.
    if (m_echo.waiting(now))
    {
        m_sync.hold(balance);
        return;
    }
    const float adjust = balance - local;
    if (std::fabs(adjust) >= core::MoneySync::k_epsilon)
    {
        m_wallet.add(adjust, now);
    }
    const float actual = m_wallet.read(now).value_or(balance);
    m_sync.set_known(actual);
    if (std::exchange(m_first_state, false))
    {
        log_info("money", std::format("sharing the host's wallet: {:.2f}", balance));
    }
    if (std::fabs(actual - balance) >= core::MoneySync::k_epsilon && !std::exchange(m_mismatch_warned, true))
    {
        log_warn("money", std::format("couldn't set the wallet to the host's {:.2f}; it is {:.2f}", balance, actual));
    }
}

} // namespace gsscoop::game
