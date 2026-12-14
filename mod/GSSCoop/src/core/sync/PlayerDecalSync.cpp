#include "PlayerDecalSync.h"

#include <utility>

namespace gsscoop::core
{

LitterRecord place_of(const std::string& decal_class, const Vec3& pos)
{
    return LitterRecord{decal_class, pos, {}, {1.f, 1.f, 1.f}, std::nullopt};
}

LitterRecord place_of(const PlayerDecalLook& look)
{
    return place_of(look.decal_class, look.actor.pos);
}

void PlayerDecalSync::clear()
{
    m_table.clear();
    m_looks.clear();
}

void PlayerDecalSync::put(NetId id, PlayerDecalLook look)
{
    m_table.put(id, place_of(look));
    m_looks[id] = std::move(look);
}

void PlayerDecalSync::remove(NetId id)
{
    m_table.remove(id);
    m_looks.erase(id);
}

const PlayerDecalLook* PlayerDecalSync::find(NetId id) const
{
    const auto it = m_looks.find(id);
    return it == m_looks.end() ? nullptr : &it->second;
}

std::vector<NetId> PlayerDecalSync::bind_nearby(const std::vector<LitterSeen>& scan, float cm)
{
    auto unbound = m_table.unbound();
    for (const LitterMatch& m : match_litter(unbound, m_table.strangers(scan), cm))
    {
        m_table.bind(m.id, m.handle);
        unbound.erase(m.id);
    }
    std::vector<NetId> left;
    left.reserve(unbound.size());
    for (const auto& [id, record] : unbound)
    {
        left.push_back(id);
    }
    return left;
}

} // namespace gsscoop::core
