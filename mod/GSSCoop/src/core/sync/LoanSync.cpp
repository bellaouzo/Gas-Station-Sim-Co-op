#include "LoanSync.h"

#include "core/Bytes.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace gsscoop::core
{
namespace
{

bool same_credits(float a, float b)
{
    return std::fabs(a - b) < k_credit_epsilon;
}

bool same_time(const EventClock& a, const EventClock& b)
{
    return a.days == b.days && a.hours == b.hours && a.minutes == b.minutes;
}

} // namespace

Bytes encode_loan_amount(float amount)
{
    ByteWriter w;
    w.f32(amount);
    return w.take();
}

std::optional<float> decode_loan_amount(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    const float amount = r.f32();
    if (!r.ok() || !r.at_end() || !std::isfinite(amount) || amount < k_credit_epsilon || amount > k_max_credits)
    {
        return std::nullopt;
    }
    return amount;
}

float loan_payment(float asked, float credits, float money)
{
    const float owed = -credits;
    if (!std::isfinite(asked) || !std::isfinite(owed) || !std::isfinite(money) || owed < k_credit_epsilon)
    {
        return 0.f;
    }
    const float pay = std::min({asked, owed, money});
    return pay >= k_credit_epsilon ? pay : 0.f;
}

LoanPayFix loan_pay_fix(float paid, float money_before, float money_after, float credits_before, float credits_after)
{
    const float taken = money_before - money_after;
    const float added = credits_after - credits_before;
    const bool money_moved = taken >= k_credit_epsilon;
    const bool credits_moved = added >= k_credit_epsilon;
    if (money_moved && credits_moved)
    {
        return {};
    }
    if (credits_moved)
    {
        return {added, 0.f};
    }
    if (money_moved)
    {
        return {0.f, taken};
    }
    return {paid, paid};
}

EventClock loan_time_left(EventClock left)
{
    left.days = std::max(left.days, 0);
    left.hours = std::max(left.hours, 0);
    left.minutes = std::max(left.minutes, 0);
    left.time_of_day = std::isfinite(left.time_of_day) ? left.time_of_day : 0.f;
    return left;
}

std::string loan_clock_text(const EventClock& left)
{
    return std::format("{}h {:02}m", left.days * 24 + left.hours, left.minutes);
}

std::optional<LoanStateMsg> LoanHost::observe(const LoanStateMsg& now)
{
    if (m_sent && same_credits(m_sent->credits, now.credits) && m_sent->timer == now.timer &&
        (!now.timer || same_time(m_sent->left, now.left)))
    {
        return std::nullopt;
    }
    m_sent = now;
    return now;
}

void LoanTimer::on_state(bool timer, const EventClock& left, double now)
{
    if (!timer && (!m_known || m_timer))
    {
        m_no_timer_since = now;
    }
    m_known = true;
    m_timer = timer;
    m_left = left;
}

LoanTimer::Step LoanTimer::step(const std::optional<EventClock>& local_left, double now) const
{
    if (!m_known)
    {
        return Step::None;
    }
    if (m_timer)
    {
        if (!local_left)
        {
            return Step::Missing;
        }
        return same_time(*local_left, m_left) ? Step::None : Step::Follow;
    }
    if (local_left && now - m_no_timer_since >= k_finish_grace)
    {
        return Step::Finish;
    }
    return Step::None;
}

void LoanClient::on_state(const LoanStateMsg& state, double now)
{
    m_timer.on_state(state.timer, state.left, now);
    m_host = state;
}

LoanClient::TimerStep LoanClient::timer(const std::optional<EventClock>& local_left, double now)
{
    switch (m_timer.step(local_left, now))
    {
    case LoanTimer::Step::Missing:
        if (!m_missing_since)
        {
            m_missing_since = now;
        }
        if (now - *m_missing_since < k_spawn_wait)
        {
            return TimerStep::None;
        }
        m_missing_since = now;
        return TimerStep::Spawn;
    case LoanTimer::Step::Follow:
        m_missing_since.reset();
        return TimerStep::Follow;
    case LoanTimer::Step::Finish:
        m_missing_since.reset();
        return TimerStep::Finish;
    case LoanTimer::Step::None:
        break;
    }
    if (local_left || !m_host || !m_host->timer)
    {
        m_missing_since.reset();
    }
    return TimerStep::None;
}

std::optional<float> LoanClient::credit_fix(float local) const
{
    if (!m_host || !std::isfinite(local) || same_credits(local, m_host->credits))
    {
        return std::nullopt;
    }
    return m_host->credits - local;
}

} // namespace gsscoop::core
