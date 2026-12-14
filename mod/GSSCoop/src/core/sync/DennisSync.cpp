#include "DennisSync.h"

#include <algorithm>
#include <utility>

namespace gsscoop::core
{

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
