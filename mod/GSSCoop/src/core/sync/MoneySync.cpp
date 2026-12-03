#include "MoneySync.h"

#include <cmath>

namespace gsscoop::core
{

std::optional<float> MoneySync::observe(float local)
{
    if (!m_known)
    {
        m_known = local;
        return std::nullopt;
    }
    const float delta = local - *m_known;
    if (std::fabs(delta) < k_epsilon)
    {
        return std::nullopt;
    }
    m_known = local;
    return delta;
}

bool plausible_money_delta(float delta)
{
    return std::isfinite(delta) && std::fabs(delta) >= MoneySync::k_epsilon && std::fabs(delta) <= 10'000'000.f;
}

bool watch_wallet(bool host, bool session_active)
{
    return host || session_active;
}

} // namespace gsscoop::core
