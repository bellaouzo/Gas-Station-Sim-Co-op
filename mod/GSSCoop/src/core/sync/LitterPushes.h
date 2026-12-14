#pragma once
// Trash knocked about by a broom (docs/systems/tools.md, "Implemented: the broom's nudge"). The machine whose
// physics moves a named piece sends its pose until the piece lies still; the others glide their copy after it.
// When two machines push one piece, the host's physics wins, then whichever stream the host took first.
#include "core/protocol/LitterMessages.h"
#include "core/sync/ItemMotion.h"
#include "core/Transport.h"
#include "core/Types.h"

#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace gsscoop::core
{

class LitterPushes
{
  public:
    static constexpr double k_interval = 0.1;
    // A copy takes this long to reach each pose, a little more than the gap between them.
    static constexpr double k_glide = 0.15;
    // The host keeps taking one player's stream for a piece until it has been quiet this long.
    static constexpr double k_claim = 0.5;
    // The game's broom gives a piece 2 s of physics, and won't again while it simulates.
    static constexpr double k_min_watch = 2.5;
    static constexpr float k_moved_cm = 1.f;
    static constexpr float k_moved_deg = 2.f;

    struct Send
    {
        LitterPushMsg msg;
        Channel channel{Channel::Unreliable};
    };

    // This machine's physics took hold of a piece; again restarts the wait for rest.
    void start(NetId id, double now, const Pose& pose);
    bool pushing(NetId id) const { return m_out.contains(id); }
    std::vector<NetId> pushed() const;
    // One reading of a pushed piece: the pose to send, if any. Once it lies still the piece is let go, after
    // a last pose with rest set if it moved at all.
    std::optional<Send> sample(NetId id, double now, const Pose& pose, PlayerId local);
    void drop(NetId id) { m_out.erase(id); }

    // A pose from another machine; false to ignore it. A client pushing the same piece gives it up.
    bool take(const LitterPushMsg& msg, double now, bool host);

    // Receiver: moves the copy from where it is shown to the new pose over k_glide.
    void glide(NetId id, double now, const Pose& from, const Pose& to);
    // Where each gliding copy goes now. A glide that reached its pose is dropped after this call.
    std::vector<std::pair<NetId, Pose>> shown(double now);

    void forget(NetId id);
    // A player left: its next stream may count from 1 again.
    void forget_player(PlayerId id);
    void clear();

  private:
    struct Out
    {
        double started{};
        Pose from;
        RestDetector rest;
        PoseGate gate;
        bool moved{};
    };
    struct Claim
    {
        PlayerId sender{k_no_player};
        double heard{};
        bool rested{};
    };
    struct Glide
    {
        Pose from;
        Pose to;
        double start{};
    };

    std::map<NetId, Out> m_out;
    std::map<NetId, Claim> m_claims;
    std::map<NetId, Glide> m_glides;
    std::map<std::pair<PlayerId, NetId>, std::uint32_t> m_seen;
    std::uint32_t m_seq{};
};

} // namespace gsscoop::core
