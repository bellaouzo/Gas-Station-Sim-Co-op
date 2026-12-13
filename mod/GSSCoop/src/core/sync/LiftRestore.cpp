#include "LiftRestore.h"

#include <set>

namespace gsscoop::core
{

std::vector<NetId> LiftRestore::due(const std::vector<LiftSeen>& lifts, double now)
{
    std::vector<NetId> out;
    std::set<NetId> seen;
    for (const LiftSeen& lift : lifts)
    {
        seen.insert(lift.lift);
        if (!lift.stranded)
        {
            m_lifts.erase(lift.lift);
            continue;
        }
        auto [it, added] = m_lifts.try_emplace(lift.lift, Watch{lift.car, now, false});
        Watch& watch = it->second;
        if (!added && watch.car != lift.car)
        {
            watch = Watch{lift.car, now, false};
        }
        if (!watch.done && now - watch.since >= k_wait)
        {
            watch.done = true;
            out.push_back(lift.lift);
        }
    }
    std::erase_if(m_lifts, [&](const auto& e) { return !seen.contains(e.first); });
    return out;
}

} // namespace gsscoop::core
