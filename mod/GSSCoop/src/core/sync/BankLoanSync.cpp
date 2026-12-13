#include "BankLoanSync.h"

#include <cmath>

namespace gsscoop::core
{
namespace
{

// Loan amounts are whole numbers in the game's list; this only absorbs float noise.
constexpr float k_amount_slack = 0.5f;

} // namespace

std::optional<std::size_t> find_loan(std::span<const float> amounts, float asked)
{
    if (!std::isfinite(asked) || asked <= 0.f)
    {
        return std::nullopt;
    }
    for (std::size_t i = 0; i < amounts.size(); ++i)
    {
        if (amounts[i] > 0.f && std::fabs(amounts[i] - asked) < k_amount_slack)
        {
            return i;
        }
    }
    return std::nullopt;
}

LoanRefusal loan_refusal(float credits, bool timer_running, bool known_loan)
{
    if (!known_loan)
    {
        return LoanRefusal::NoSuchLoan;
    }
    if (!std::isfinite(credits) || std::fabs(credits) >= k_credit_epsilon)
    {
        return LoanRefusal::Owed;
    }
    return timer_running ? LoanRefusal::Running : LoanRefusal::None;
}

const char* refusal_text(LoanRefusal refusal)
{
    switch (refusal)
    {
    case LoanRefusal::None:
        return "none";
    case LoanRefusal::Owed:
        return "a loan is still owed";
    case LoanRefusal::Running:
        return "a loan deadline still runs";
    case LoanRefusal::NoSuchLoan:
        return "no such loan";
    }
    return "unknown";
}

std::optional<BankLoanStateMsg> BankLoanHost::observe(const BankLoanStateMsg& now)
{
    if (m_sent && m_sent->timer == now.timer &&
        (!now.timer || (m_sent->left.days == now.left.days && m_sent->left.hours == now.left.hours &&
                        m_sent->left.minutes == now.left.minutes)))
    {
        return std::nullopt;
    }
    m_sent = now;
    return now;
}

void BankLoanClient::on_state(const BankLoanStateMsg& state, double now)
{
    m_timer.on_state(state.timer, state.left, now);
    if (!state.timer)
    {
        m_spawned_at.reset();
    }
    m_host = state;
}

BankLoanClient::Step BankLoanClient::step(const std::optional<EventClock>& local_left, double now)
{
    switch (m_timer.step(local_left, now))
    {
    case LoanTimer::Step::Missing:
        if (m_spawned_at && now - *m_spawned_at < k_spawn_retry)
        {
            return Step::None;
        }
        m_spawned_at = now;
        return Step::Spawn;
    case LoanTimer::Step::Follow:
        return Step::Follow;
    case LoanTimer::Step::Finish:
        return Step::Finish;
    case LoanTimer::Step::None:
        break;
    }
    return Step::None;
}

} // namespace gsscoop::core
