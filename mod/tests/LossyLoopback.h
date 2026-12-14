#pragma once
// A Loopback whose every node sends through a LossModel. Each delivery round is one unit of time.
#include "core/LossModel.h"
#include "SessionLoopback.h"

#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace gsscoop::test
{

class LossyLoopback final : public Loopback
{
  public:
    explicit LossyLoopback(const LossPolicy& policy, std::string map = "Station")
        : Loopback(std::move(map)), m_policy(policy)
    {
    }

    // one round, so a test can send between rounds while packets are still in flight
    void step() { deliver_round(); }
    // rounds so far
    double now() const { return m_now; }
    // Everything the node sends from now on is lost, as when its game stops answering. Node 0 is the host,
    // node i + 1 is client i.
    void silence(std::size_t node) { m_silent.insert(node); }

  protected:
    std::vector<Sent> outgoing(std::size_t node, FakeTransport& from) override
    {
        if (node == 0)
        {
            ++m_now; // the host goes first every round
        }
        LossModel& m = model(node);
        for (auto& s : std::exchange(from.sent, {}))
        {
            if (!m_silent.contains(node))
            {
                m.push(s.peer, std::move(s.data), s.channel, m_now);
            }
        }
        return to_sent(m.take_due(m_now));
    }

    std::vector<Sent> held_for(std::size_t node, PeerId peer) override { return to_sent(model(node).take_peer(peer)); }

    bool holding() const override
    {
        return std::any_of(m_models.begin(), m_models.end(), [](const LossModel& m) { return !m.empty(); });
    }

  private:
    LossModel& model(std::size_t node)
    {
        while (m_models.size() <= node)
        {
            LossPolicy p = m_policy;
            p.seed = m_policy.seed * 1000u + static_cast<std::uint32_t>(m_models.size());
            m_models.emplace_back(p);
        }
        return m_models[node];
    }

    static std::vector<Sent> to_sent(std::vector<HeldPacket> packets)
    {
        std::vector<Sent> out;
        out.reserve(packets.size());
        for (auto& p : packets)
        {
            out.push_back({p.peer, std::move(p.data), p.channel});
        }
        return out;
    }

    LossPolicy m_policy;
    std::vector<LossModel> m_models;
    std::set<std::size_t> m_silent;
    double m_now{};
};

inline LossPolicy lossy_policy(std::uint32_t seed)
{
    return LossPolicy{seed, 1.0, 2.0, 10.0, 5.0};
}

// False if a transform ever names a player this node did not know about at that moment: a puppet made
// from it would never be removed.
inline bool no_ghost_transforms(const std::vector<SessionEvent>& events)
{
    std::set<PlayerId> known;
    for (const auto& e : events)
    {
        if (const auto* j = std::get_if<ev::RemoteJoined>(&e))
        {
            known.insert(j->player.id);
        }
        else if (const auto* l = std::get_if<ev::RemoteLeft>(&e))
        {
            known.erase(l->id);
        }
        else if (const auto* t = std::get_if<ev::RemoteTransform>(&e); t && !known.contains(t->transform.id))
        {
            return false;
        }
    }
    return true;
}

} // namespace gsscoop::test
