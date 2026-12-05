#include "ItemTable.h"

namespace gsscoop::core
{

void ItemTable::put(NetId id, ItemRecord record)
{
    if (id != k_no_entity)
    {
        m_items[id] = std::move(record);
    }
}

void ItemTable::remove(NetId id)
{
    m_items.erase(id);
}

ItemVerdict ItemTable::update(PlayerId from, NetId id, ItemPhase phase, const Vec3& pos, const Rot3& rot)
{
    auto it = m_items.find(id);
    if (it == m_items.end() || from == k_no_player)
    {
        return ItemVerdict::Unknown;
    }
    ItemRecord& r = it->second;
    const bool mine = r.owner == from;
    switch (phase)
    {
    case ItemPhase::Held:
        if (!mine && r.owner != k_no_player && r.phase == ItemPhase::Held)
        {
            return ItemVerdict::Refused;
        }
        r.owner = from;
        break;
    case ItemPhase::Moving:
        if (!mine)
        {
            return ItemVerdict::Refused;
        }
        break;
    case ItemPhase::Resting:
        if (!mine)
        {
            return ItemVerdict::Refused;
        }
        r.owner = k_no_player;
        break;
    default:
        return ItemVerdict::Refused;
    }
    r.phase = phase;
    r.pos = pos;
    r.rot = rot;
    return ItemVerdict::Accepted;
}

bool ItemTable::move(PlayerId from, NetId id, const Vec3& pos, const Rot3& rot)
{
    auto it = m_items.find(id);
    if (it == m_items.end() || from == k_no_player || it->second.owner != from)
    {
        return false;
    }
    it->second.pos = pos;
    it->second.rot = rot;
    return true;
}

bool ItemTable::remove_by(PlayerId from, NetId id)
{
    auto it = m_items.find(id);
    if (it == m_items.end() || from == k_no_player || it->second.owner != from)
    {
        return false;
    }
    m_items.erase(it);
    return true;
}

std::vector<NetId> ItemTable::hand_over(PlayerId from, PlayerId to)
{
    std::vector<NetId> out;
    if (from == k_no_player || to == k_no_player)
    {
        return out;
    }
    for (auto& [id, r] : m_items)
    {
        if (r.owner == from)
        {
            r.owner = to;
            r.phase = ItemPhase::Moving;
            out.push_back(id);
        }
    }
    return out;
}

void ItemTable::set_state(const ItemStateMsg& state)
{
    auto it = m_items.find(state.id);
    if (it == m_items.end())
    {
        return;
    }
    it->second.owner = state.owner;
    it->second.phase = state.phase;
    it->second.pos = state.pos;
    it->second.rot = state.rot;
}

const ItemRecord* ItemTable::find(NetId id) const
{
    auto it = m_items.find(id);
    return it == m_items.end() ? nullptr : &it->second;
}

bool ItemTable::held_by_other(NetId id, PlayerId player) const
{
    const ItemRecord* r = find(id);
    return r && r->phase == ItemPhase::Held && r->owner != k_no_player && r->owner != player;
}

ItemStateMsg ItemTable::state_msg(NetId id, bool refused) const
{
    ItemStateMsg msg;
    msg.id = id;
    msg.refused = refused;
    if (const ItemRecord* r = find(id))
    {
        msg.owner = r->owner;
        msg.phase = r->phase;
        msg.pos = r->pos;
        msg.rot = r->rot;
    }
    return msg;
}

std::vector<ItemSpawnMsg> ItemTable::snapshot() const
{
    std::vector<ItemSpawnMsg> out;
    for (const auto& [id, r] : m_items)
    {
        // The joiner's world came from a save, so an item may already lie where it is now.
        out.push_back(ItemSpawnMsg{id, r.item_class, r.pos, r.rot, r.owner, r.phase, 0, true, r.pos});
    }
    return out;
}

std::vector<NetId> ItemTable::ids() const
{
    std::vector<NetId> out;
    out.reserve(m_items.size());
    for (const auto& [id, r] : m_items)
    {
        out.push_back(id);
    }
    return out;
}

std::size_t ItemTable::unsettled(PlayerId local) const
{
    std::size_t n = 0;
    for (const auto& [id, r] : m_items)
    {
        if (r.phase != ItemPhase::Resting && !(r.phase == ItemPhase::Held && r.owner == local))
        {
            ++n;
        }
    }
    return n;
}

} // namespace gsscoop::core
