#include "BeltStall.h"

#include <algorithm>

namespace gsscoop::core
{

bool loose_product(const SpawnBlocker& b)
{
    return b.product && !b.in_checkout && !b.held && !b.shared;
}

BeltStall::Change BeltStall::update(const BeltSample& sample)
{
    const float limit = std::max(sample.max_gap, 0.f) + k_grace;
    if (sample.left <= 0 || sample.since_spawn <= limit)
    {
        const bool was = m_stalled;
        reset();
        return was ? Change::Resumed : Change::None;
    }
    if (!m_stalled)
    {
        m_stalled = true;
        m_next = sample.since_spawn + k_grace;
        return Change::Stalled;
    }
    if (sample.since_spawn >= m_next)
    {
        m_next = sample.since_spawn + k_grace;
        return Change::StillStalled;
    }
    return Change::None;
}

void BeltStall::reset()
{
    m_stalled = false;
    m_next = 0.f;
}

} // namespace gsscoop::core
