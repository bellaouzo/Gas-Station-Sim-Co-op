#include "MoneyShare.h"

#include "game/engine/Log.h"

#include <cmath>
#include <format>
#include <utility>

namespace gsscoop::game
{

void MoneyShare::start(core::Role role)
{
    m_role = role;
    m_running = true;
    m_sync.reset();
    m_first_state = true;
    m_mismatch_warned = false;
    m_watching = false;
}

void MoneyShare::stop()
{
    m_running = false;
    m_sync.reset();
}

void MoneyShare::tick(core::Session& session, double now)
{
    if (!m_running || !core::watch_wallet(m_role == core::Role::Host, session.active()))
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
    if (const auto held = m_sync.take_held())
    {
        log_info("money", std::format("wallet readable again, applying the host's {:.2f}", *held));
        apply_state(session, *held, *local, now);
        return;
    }
    const auto delta = m_sync.observe(*local);
    if (!delta)
    {
        return;
    }
    if (m_role == core::Role::Host)
    {
        session.broadcast(core::MoneyStateMsg{*local});
    }
    else
    {
        session.send_to_host(core::MoneyDeltaMsg{*delta});
        log_verbose("money", std::format("sent local change {:+.2f}", *delta));
    }
}

void MoneyShare::on_join(core::Session& session, core::PlayerId id, double now)
{
    if (m_running)
    {
        if (const auto local = m_wallet.read(now))
        {
            session.send_to_player(id, core::MoneyStateMsg{*local});
        }
    }
}

void MoneyShare::on_delta(core::Session& session, core::PlayerId from, float delta, double now)
{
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
        session.broadcast(core::MoneyStateMsg{*actual});
        log_verbose("money", std::format("player {} {:+.2f}, shared balance {:.2f}", from, delta, *actual));
    }
}

void MoneyShare::on_state(core::Session& session, float balance, double now)
{
    if (!m_running)
    {
        return;
    }
    const auto local = m_wallet.read(now);
    if (!local)
    {
        if (!m_sync.held())
        {
            log_info("money", std::format("can't read the wallet yet, holding the host's {:.2f}", balance));
        }
        m_sync.hold(balance);
        return;
    }
    m_sync.take_held();  // this one is newer
    apply_state(session, balance, *local, now);
}

void MoneyShare::apply_state(core::Session& session, float balance, float local, double now)
{
    // Report a change made since the last tick before overwriting it, or it would be lost.
    if (const auto pending = m_sync.observe(local))
    {
        session.send_to_host(core::MoneyDeltaMsg{*pending});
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
