#include "LoanBikerSync.h"

#include "LoanSync.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{

std::optional<LoanBikerMsg> BikerHost::started(float credits)
{
    m_paid = false;
    m_active = std::isfinite(credits) && credits <= -k_credit_epsilon;
    if (!m_active)
    {
        return std::nullopt;
    }
    return LoanBikerMsg{LoanBikerStep::Started, std::min(-credits, k_max_credits)};
}

std::optional<LoanBikerMsg> BikerHost::ran(float money_before, float money_after)
{
    const float drop = money_before - money_after;
    if (!m_active || m_paid || !std::isfinite(drop) || drop < k_credit_epsilon)
    {
        return std::nullopt;
    }
    m_paid = true;
    return LoanBikerMsg{LoanBikerStep::Paid, std::min(drop, k_max_credits)};
}

bool BikerScene::request(float debt, double now)
{
    if (waiting() || playing() || !std::isfinite(debt) || debt <= 0.f)
    {
        return false;
    }
    m_stage = Stage::Requested;
    m_debt = debt;
    m_since = now;
    m_add_due = true;
    m_read = false;
    m_paid.reset();
    return true;
}

BikerScene::Init BikerScene::init(double now)
{
    if (!waiting())
    {
        return Init::Extra;
    }
    m_stage = Stage::Playing;
    m_since = now;
    m_add_due = false;
    return Init::Ours;
}

float BikerScene::credits_read(bool ours)
{
    if (ours && m_stage == Stage::Playing && !m_read)
    {
        m_read = true;
        return -m_debt;
    }
    return 0.f;
}

bool BikerScene::pay_reached(double now)
{
    if (m_stage != Stage::Playing)
    {
        return false;
    }
    m_stage = Stage::Paying;
    m_since = now;
    return true;
}

bool BikerScene::take_widget(double now)
{
    if (m_stage != Stage::Paying || now - m_since < k_biker_pay_delay)
    {
        return false;
    }
    m_stage = Stage::Idle;
    return true;
}

bool BikerScene::finished()
{
    if (!playing())
    {
        return false;
    }
    m_stage = Stage::Idle;
    return true;
}

float BikerScene::taken(std::optional<float> money, std::optional<float> credits) const
{
    if (m_paid)
    {
        return *m_paid;
    }
    // Not paid on the host yet, so the shared wallet and debt still hold what its PayLoan will see.
    if (!money || !credits || !std::isfinite(*money) || !std::isfinite(*credits) || *credits >= 0.f)
    {
        return 0.f;
    }
    return std::clamp(std::min(*money, -*credits), 0.f, k_max_credits);
}

bool BikerScene::expire(double now)
{
    const bool stale = (waiting() && now - m_since > k_biker_start_wait) ||
                       (m_stage == Stage::Playing && now - m_since > k_biker_max_length);
    if (stale)
    {
        m_stage = Stage::Idle;
        m_add_due = false;
    }
    return stale;
}

} // namespace gsscoop::core
