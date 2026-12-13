#include "TankerHoseSync.h"

#include <iterator>
#include <string_view>

namespace gsscoop::core
{
namespace
{

bool same_vec(const Vec3& a, const Vec3& b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

} // namespace

bool same_hose(const HoseState& a, const HoseState& b)
{
    return a.flags == b.flags && a.target == b.target && same_vec(a.target_pos, b.target_pos) && a.sound == b.sound &&
           same_vec(a.sound_pos, b.sound_pos);
}

TankerHoseMsg hose_msg(NetId tanker, const HoseState& state)
{
    return TankerHoseMsg{tanker, state.flags, state.target, state.target_pos, state.sound, state.sound_pos};
}

HoseState hose_state(const TankerHoseMsg& msg)
{
    return HoseState{msg.flags, msg.target, msg.target_pos, msg.sound, msg.sound_pos};
}

bool waits_for_valve(const HoseState& state, bool automatic_valve)
{
    const std::string_view target = state.target;
    const bool at_magazine = target == "FuelMagazine_C" || target.ends_with(".FuelMagazine_C");
    return !automatic_valve && (state.flags & k_hose_out) && !(state.flags & k_hose_gone) && at_magazine;
}

std::optional<TankerHoseMsg> HoseHost::observe(NetId tanker, const HoseState& state)
{
    if (tanker == k_no_entity)
    {
        return std::nullopt;
    }
    const auto it = m_sent.find(tanker);
    if (it != m_sent.end() && same_hose(it->second, state))
    {
        return std::nullopt;
    }
    m_sent[tanker] = state;
    return hose_msg(tanker, state);
}

std::vector<TankerHoseMsg> HoseHost::drop_missing(const std::set<NetId>& live)
{
    std::vector<TankerHoseMsg> out;
    for (auto it = m_sent.begin(); it != m_sent.end();)
    {
        if (live.contains(it->first))
        {
            ++it;
            continue;
        }
        out.push_back(TankerHoseMsg{it->first, k_hose_gone, {}, {}, {}, {}});
        it = m_sent.erase(it);
    }
    return out;
}

std::vector<TankerHoseMsg> HoseHost::snapshot() const
{
    std::vector<TankerHoseMsg> out;
    for (const auto& [tanker, state] : m_sent)
    {
        out.push_back(hose_msg(tanker, state));
    }
    return out;
}

void HoseClient::on_msg(const TankerHoseMsg& msg)
{
    if (msg.flags & k_hose_gone)
    {
        m_tankers.erase(msg.tanker);
        return;
    }
    m_tankers[msg.tanker] = hose_state(msg);
}

const HoseState* HoseClient::find(NetId tanker) const
{
    const auto it = m_tankers.find(tanker);
    return it == m_tankers.end() ? nullptr : &it->second;
}

bool PourWatch::feed(float litres, double now)
{
    if (m_last && litres < *m_last - 0.001f)
    {
        m_last_drop = now;
    }
    m_last = litres;
    m_pouring = m_last_drop >= 0.0 && now - m_last_drop <= k_hold;
    return m_pouring;
}

} // namespace gsscoop::core
