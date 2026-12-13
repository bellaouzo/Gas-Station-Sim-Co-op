#include "DennisSync.h"

#include <algorithm>
#include <utility>

namespace gsscoop::core
{

std::optional<DennisSpawnMsg> DennisRoster::add(EntityHandle pawn, DennisSpawnMsg spawn,
                                                const std::function<NetId()>& allocate)
{
    if (pawn == 0 || m_by_handle.contains(pawn) || m_left.contains(pawn))
    {
        return std::nullopt;
    }
    spawn.id = allocate();
    m_by_handle[pawn] = spawn.id;
    m_pawns[spawn.id] = spawn;
    return spawn;
}

NetId DennisRoster::remove(EntityHandle handle)
{
    const auto it = m_by_handle.find(handle);
    if (it == m_by_handle.end())
    {
        return k_no_entity;
    }
    const NetId id = it->second;
    m_by_handle.erase(it);
    m_pawns.erase(id);
    m_left.insert(handle);
    return id;
}

void DennisRoster::seen(const std::vector<EntityHandle>& found)
{
    std::erase_if(
        m_left, [&found](EntityHandle handle) { return std::find(found.begin(), found.end(), handle) == found.end(); });
}

NetId DennisRoster::id_of(EntityHandle handle) const
{
    const auto it = m_by_handle.find(handle);
    return it != m_by_handle.end() ? it->second : k_no_entity;
}

std::vector<EntityHandle> DennisRoster::handles() const
{
    std::vector<EntityHandle> out;
    out.reserve(m_by_handle.size());
    for (const auto& [handle, id] : m_by_handle)
    {
        out.push_back(handle);
    }
    return out;
}

bool DennisRoster::on_spawn(const DennisSpawnMsg& spawn)
{
    return spawn.id != k_no_entity && !m_gone.contains(spawn.id) && m_pawns.emplace(spawn.id, spawn).second;
}

bool DennisRoster::on_gone(NetId id)
{
    if (m_pawns.erase(id) == 0)
    {
        return false;
    }
    m_gone.insert(id);
    if (m_gone.size() > k_dennis_gone_kept)
    {
        m_gone.erase(m_gone.begin());
    }
    return true;
}

const DennisSpawnMsg* DennisRoster::find(NetId id) const
{
    const auto it = m_pawns.find(id);
    return it != m_pawns.end() ? &it->second : nullptr;
}

void DennisRoster::clear()
{
    m_pawns.clear();
    m_by_handle.clear();
    m_left.clear();
    m_gone.clear();
}

std::uint8_t DennisGait::update(float speed, double now)
{
    if (speed >= k_dennis_walk_speed)
    {
        m_last_fast = now;
    }
    return m_last_fast >= 0.0 && now - m_last_fast <= k_dennis_stop_delay ? k_path_moving : k_path_idle;
}

void DennisArrival::laughed(std::string sound, double now)
{
    m_sound = std::move(sound);
    m_at = now;
}

std::optional<std::string> DennisArrival::take(double now)
{
    std::string sound = std::exchange(m_sound, {});
    if (sound.empty() || now - m_at > k_dennis_laugh_wait)
    {
        return std::nullopt;
    }
    return sound;
}

void DennisLines::hold(const DennisSoundMsg& msg, double now)
{
    if (m_held.size() >= k_dennis_sounds_held)
    {
        m_held.erase(m_held.begin());
    }
    m_held.push_back({msg, now});
}

std::vector<DennisSoundMsg> DennisLines::take(NetId id, double now)
{
    std::vector<DennisSoundMsg> out;
    std::erase_if(m_held, [&](const Held& held) {
        if (now - held.at > k_dennis_sound_hold)
        {
            return true;
        }
        if (held.msg.id != id)
        {
            return false;
        }
        out.push_back(held.msg);
        return true;
    });
    return out;
}

void DennisLines::drop(NetId id)
{
    std::erase_if(m_held, [id](const Held& held) { return held.msg.id == id; });
}

std::optional<PlayerId> dennis_bomb_target(const DennisBombState& dennis, const std::vector<DennisBombPlayer>& players)
{
    if (dennis.cooldown || dennis.hit_react || dennis.speed > 0.f)
    {
        return std::nullopt;
    }
    std::optional<PlayerId> best;
    float best_sq = k_dennis_bomb_range * k_dennis_bomb_range;
    for (const DennisBombPlayer& player : players)
    {
        const float dx = player.pos.x - dennis.pos.x;
        const float dy = player.pos.y - dennis.pos.y;
        const float dz = player.pos.z - dennis.pos.z;
        const float sq = dx * dx + dy * dy + dz * dz;
        if (player.id != k_no_player && sq <= best_sq)
        {
            best = player.id;
            best_sq = sq;
        }
    }
    return best;
}

} // namespace gsscoop::core
