#pragma once
// Pump tip popups on every screen (docs/systems/satisfaction.md, "Implemented: tip popup for everyone").
// Only the popup: the money and the TIP_TIMES stat go their own ways.
#include "core/protocol/FuelMessages.h"
#include "core/ScopedSet.h"
#include "core/Types.h"

#include <cstddef>
#include <string>
#include <vector>

namespace gsscoop::core
{

// Who earned a tip that came in, and what this machine does with it.
struct TipRoute
{
    PlayerId earner{k_no_player};
    bool show{};  // pop it up here
    bool relay{}; // host: pass it on to every player but the earner
};

// A tip from `from` (always the host on a client). The host takes the earner from the connection, never
// from the sender field, so a client can't pass its tips off as another player's.
TipRoute route_tip(bool host, PlayerId local, PlayerId from, const FuelTipMsg& msg);

// "player 2 got a $1.20 tip at pump 3"
std::string tip_text(PlayerId earner, NetId station, float amount);

// One machine's pump tips: this player's own to send, and other players' to show.
class TipQueue
{
  public:
    static constexpr std::size_t k_max_queued = 8;

    // The game here showed a tip popup. Kept to send unless this machine is replaying another player's tip,
    // the pump has no id or the amount is no tip.
    bool local(NetId station, float amount);
    // What to send, with sender set; kept while this machine has no player id yet.
    std::vector<FuelTipMsg> take_outgoing(PlayerId local);

    // Another player's tip, with sender set to the earner, to show on the next frame.
    bool incoming(const FuelTipMsg& msg);
    std::vector<FuelTipMsg> take_incoming();

    // While the returned guard lives, popups the game shows are this machine replaying someone else's tip.
    [[nodiscard]] ScopedSet<bool> replay() { return ScopedSet<bool>(m_replaying, true); }
    bool replaying() const { return m_replaying; }

    void clear();

  private:
    std::vector<FuelTipMsg> m_outgoing;
    std::vector<FuelTipMsg> m_incoming;
    bool m_replaying{};
};

} // namespace gsscoop::core
