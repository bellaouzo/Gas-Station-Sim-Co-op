#pragma once
// Runs what this game sends through a LossModel before the real transport sees it, to try the mod over
// a laggy or lossy connection. Only the sending side is affected.
#include "core/LossModel.h"
#include "core/Transport.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace gsscoop::net
{

class LossyTransport final : public core::Transport
{
  public:
    // inner is not owned and must outlive this; clock is in seconds
    LossyTransport(core::Transport& inner, const core::LossPolicy& policy, std::function<double()> clock);

    void send(core::PeerId peer, core::Bytes data, core::Channel channel) override;
    void disconnect(core::PeerId peer) override;
    std::vector<core::TransportEvent> poll() override;
    void stop() override;
    bool running() const override { return m_inner.running(); }
    std::optional<int> round_trip_ms(core::PeerId peer) const override { return m_inner.round_trip_ms(peer); }
    void flush() override;
    std::uint64_t send_failures() const override { return m_inner.send_failures(); }

    const core::LossPolicy& policy() const { return m_model.policy(); }
    std::size_t held() const { return m_model.size(); }

  private:
    void forward(std::vector<core::HeldPacket> packets);

    core::Transport& m_inner;
    core::LossModel m_model;
    std::function<double()> m_clock;
};

} // namespace gsscoop::net
