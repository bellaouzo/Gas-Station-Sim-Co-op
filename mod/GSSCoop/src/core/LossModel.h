#pragma once
// A seeded model of a bad network, for tests and for trying the mod over a poor connection. Time is in
// whatever unit the caller's clock uses.
#include "Transport.h"
#include "Types.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <random>
#include <vector>

namespace gsscoop::core
{

struct LossPolicy
{
    std::uint32_t seed{};
    double lag{};
    // Unreliable packets land up to this much either side of lag, so they reorder among themselves and
    // can beat a reliable packet sent before them, as when ENet has to resend that one.
    double jitter{};
    double loss_percent{};      // unreliable only
    double duplicate_percent{}; // unreliable only

    bool active() const { return lag > 0 || jitter > 0 || loss_percent > 0 || duplicate_percent > 0; }
};

struct HeldPacket
{
    PeerId peer{};
    Bytes data;
    Channel channel{};
};

// Reliable packets are only delayed, never dropped, duplicated or reordered.
class LossModel
{
  public:
    explicit LossModel(const LossPolicy& policy);

    void push(PeerId peer, Bytes data, Channel channel, double now);
    std::vector<HeldPacket> take_due(double now);
    // everything still held for the peer, in the order it would have landed
    std::vector<HeldPacket> take_peer(PeerId peer);
    std::vector<HeldPacket> take_all();

    bool empty() const { return m_held.empty(); }
    std::size_t size() const { return m_held.size(); }
    const LossPolicy& policy() const { return m_policy; }

  private:
    bool roll(double percent);
    double unreliable_delay();

    LossPolicy m_policy;
    std::mt19937 m_rng;
    std::multimap<double, HeldPacket> m_held; // by due time; equal times keep the order they were pushed
    double m_last_reliable_due{};
};

} // namespace gsscoop::core
