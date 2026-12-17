#include "LitterSync.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

namespace gsscoop::core
{
namespace
{

float distance(const Vec3& a, const Vec3& b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

} // namespace

LitterSpawnMsg spawn_msg(NetId id, const LitterRecord& record, std::uint32_t token)
{
    LitterSpawnMsg msg{id, record.item_class, record.pos, record.rot, record.scale, token, {}};
    if (record.decal)
    {
        msg.decal.push_back(*record.decal);
    }
    return msg;
}

LitterRecord record_of(const LitterSpawnMsg& msg)
{
    LitterRecord r{msg.item_class, msg.pos, msg.rot, msg.scale, std::nullopt};
    if (!msg.decal.empty())
    {
        r.decal = msg.decal.front();
    }
    return r;
}

bool reports_clean(const LitterRecord& record)
{
    return !record.decal || !record.decal->fake;
}

std::vector<LitterMatch> match_litter(const std::map<NetId, LitterRecord>& wanted, const std::vector<LitterSeen>& seen,
                                      float tolerance)
{
    struct Pair
    {
        float d;
        NetId id;
        std::size_t index;
    };
    std::vector<Pair> pairs;
    for (const auto& [id, record] : wanted)
    {
        for (std::size_t i = 0; i < seen.size(); ++i)
        {
            if (seen[i].record.item_class != record.item_class)
            {
                continue;
            }
            const float d = distance(seen[i].record.pos, record.pos);
            if (d <= tolerance)
            {
                pairs.push_back(Pair{d, id, i});
            }
        }
    }
    std::sort(pairs.begin(), pairs.end(),
              [](const Pair& a, const Pair& b) { return std::tie(a.d, a.id, a.index) < std::tie(b.d, b.id, b.index); });
    std::vector<LitterMatch> out;
    std::vector<bool> used_seen(seen.size());
    std::map<NetId, bool> used_id;
    for (const Pair& p : pairs)
    {
        if (used_seen[p.index] || used_id[p.id])
        {
            continue;
        }
        used_seen[p.index] = true;
        used_id[p.id] = true;
        out.push_back(LitterMatch{p.id, seen[p.index].handle});
    }
    return out;
}

void LitterSync::clear()
{
    m_records.clear();
    m_by_handle.clear();
    m_first_seen.clear();
    m_returned.clear();
    m_last_pos.clear();
    m_tokens.clear();
    m_next_token = 0;
}

void LitterSync::put(NetId id, LitterRecord record)
{
    m_records[id].record = std::move(record);
}

void LitterSync::move(NetId id, const Vec3& pos, const Rot3& rot)
{
    if (auto it = m_records.find(id); it != m_records.end())
    {
        it->second.record.pos = pos;
        it->second.record.rot = rot;
    }
}

void LitterSync::bind(NetId id, EntityHandle handle)
{
    auto it = m_records.find(id);
    if (it == m_records.end() || handle == 0)
    {
        return;
    }
    if (auto old = m_by_handle.find(handle); old != m_by_handle.end() && old->second != id)
    {
        m_records[old->second].handle.reset();
    }
    if (it->second.handle)
    {
        m_by_handle.erase(*it->second.handle);
    }
    it->second.handle = handle;
    m_by_handle[handle] = id;
    forget_stranger(handle);
}

void LitterSync::remove(NetId id)
{
    auto it = m_records.find(id);
    if (it == m_records.end())
    {
        return;
    }
    if (it->second.handle)
    {
        m_by_handle.erase(*it->second.handle);
    }
    m_records.erase(it);
}

const LitterRecord* LitterSync::find(NetId id) const
{
    auto it = m_records.find(id);
    return it == m_records.end() ? nullptr : &it->second.record;
}

NetId LitterSync::id_of(EntityHandle handle) const
{
    auto it = m_by_handle.find(handle);
    return it == m_by_handle.end() ? k_no_entity : it->second;
}

std::optional<EntityHandle> LitterSync::handle_of(NetId id) const
{
    auto it = m_records.find(id);
    return it == m_records.end() ? std::nullopt : it->second.handle;
}

std::vector<NetId> LitterSync::ids() const
{
    std::vector<NetId> out;
    out.reserve(m_records.size());
    for (const auto& [id, entry] : m_records)
    {
        out.push_back(id);
    }
    return out;
}

std::vector<NetId> LitterSync::vanished(const std::vector<LitterSeen>& scan) const
{
    std::unordered_map<EntityHandle, const std::string*> present;
    for (const auto& s : scan)
    {
        present.emplace(s.handle, &s.record.item_class);
    }
    return vanished([&](EntityHandle handle) {
        const auto it = present.find(handle);
        return it == present.end() ? nullptr : it->second;
    });
}

std::vector<NetId> LitterSync::vanished(const ClassOf& class_of) const
{
    std::vector<NetId> out;
    for (const auto& [id, entry] : m_records)
    {
        if (!entry.handle)
        {
            continue;
        }
        // A new actor at a freed address is a different piece.
        const std::string* now = class_of(*entry.handle);
        if (!now || *now != entry.record.item_class)
        {
            out.push_back(id);
        }
    }
    return out;
}

std::vector<LitterSeen> LitterSync::strangers(const std::vector<LitterSeen>& scan) const
{
    std::vector<LitterSeen> out;
    for (const auto& s : scan)
    {
        if (!m_by_handle.contains(s.handle))
        {
            out.push_back(s);
        }
    }
    return out;
}

std::map<NetId, LitterRecord> LitterSync::unbound() const
{
    std::map<NetId, LitterRecord> out;
    for (const auto& [id, entry] : m_records)
    {
        if (!entry.handle)
        {
            out.emplace(id, entry.record);
        }
    }
    return out;
}

std::vector<LitterSeen> LitterSync::due(const std::vector<LitterSeen>& strangers, double now, double grace)
{
    std::unordered_set<EntityHandle> present;
    std::vector<LitterSeen> out;
    for (const auto& s : strangers)
    {
        present.insert(s.handle);
        const double first = m_first_seen.try_emplace(s.handle, now).first->second;
        if (now - first >= grace && m_returned.insert(s.handle).second)
        {
            out.push_back(s);
        }
    }
    std::erase_if(m_first_seen, [&](const auto& kv) { return !present.contains(kv.first); });
    std::erase_if(m_returned, [&](EntityHandle h) { return !present.contains(h); });
    return out;
}

void LitterSync::forget_stranger(EntityHandle handle)
{
    m_first_seen.erase(handle);
    m_returned.erase(handle);
}

std::vector<LitterSeen> LitterSync::settled(const std::vector<LitterSeen>& strangers, float cm)
{
    std::unordered_map<EntityHandle, Vec3> seen;
    std::vector<LitterSeen> out;
    for (const auto& s : strangers)
    {
        seen.emplace(s.handle, s.record.pos);
        const auto it = m_last_pos.find(s.handle);
        if (it != m_last_pos.end() && distance(it->second, s.record.pos) <= cm)
        {
            out.push_back(s);
        }
    }
    m_last_pos = std::move(seen);
    return out;
}

std::uint32_t LitterSync::next_token(PlayerId local)
{
    return (std::uint32_t{local} << 24) | (++m_next_token & 0xFFFFFFu);
}

std::optional<EntityHandle> LitterSync::take_token(std::uint32_t token)
{
    auto it = m_tokens.find(token);
    if (it == m_tokens.end())
    {
        return std::nullopt;
    }
    const EntityHandle h = it->second;
    m_tokens.erase(it);
    return h;
}

} // namespace gsscoop::core
