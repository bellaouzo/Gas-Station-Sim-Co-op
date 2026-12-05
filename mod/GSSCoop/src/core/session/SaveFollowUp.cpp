#include "SaveFollowUp.h"

namespace gsscoop::core
{

void SaveFollowUp::on_game_saved(bool unsettled)
{
    m_waiting = unsettled;
    m_settled_since.reset();
    m_not_before = 0.0;
}

bool SaveFollowUp::due(bool unsettled, double now)
{
    if (!m_waiting)
    {
        return false;
    }
    if (unsettled)
    {
        m_settled_since.reset();
        return false;
    }
    if (!m_settled_since)
    {
        m_settled_since = now;
    }
    return now - *m_settled_since >= k_quiet && now >= m_not_before;
}

void SaveFollowUp::started()
{
    m_waiting = false;
    m_settled_since.reset();
}

void SaveFollowUp::failed(double now)
{
    m_not_before = now + k_retry;
}

void SaveFollowUp::reset()
{
    m_waiting = false;
    m_settled_since.reset();
    m_not_before = 0.0;
}

} // namespace gsscoop::core
