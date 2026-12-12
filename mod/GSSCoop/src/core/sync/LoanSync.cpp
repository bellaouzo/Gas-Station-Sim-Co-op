#include "LoanSync.h"

#include "core/Bytes.h"

#include <algorithm>
#include <cmath>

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

void LoanClient::on_state(const LoanStateMsg& state, double now)
{
    if (!state.timer && (!m_host || m_host->timer))
    {
        m_no_timer_since = now;
    }
    m_host = state;
}

std::optional<float> LoanClient::credit_fix(float local) const
{
    if (!m_host || !std::isfinite(local) || same_credits(local, m_host->credits))
    {
        return std::nullopt;
    }
    return m_host->credits - local;
}

LoanClient::TimerStep LoanClient::timer(const std::optional<EventClock>& local_left, double now) const
{
    if (!m_host)
    {
        return TimerStep::None;
    }
    if (m_host->timer)
    {
        if (!local_left)
        {
            return TimerStep::Missing;
        }
        return same_time(*local_left, m_host->left) ? TimerStep::None : TimerStep::Follow;
    }
    if (local_left && now - m_no_timer_since >= k_finish_grace)
    {
        return TimerStep::Finish;
    }
    return TimerStep::None;
}

} // namespace gsscoop::core
