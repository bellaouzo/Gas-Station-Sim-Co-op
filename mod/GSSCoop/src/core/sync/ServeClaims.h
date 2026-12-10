#pragma once
// Which client serves which host customer (the Serve action, docs/protocol.md "Actions"). A client
// asks when its checkout or fill of a host customer starts and says when it stops without a result
// (ServeTracker); the host keeps the record (ServeClaims) and marks the customer as served in its game.
#include "core/protocol/ActionMessages.h"

#include <map>
#include <optional>
#include <set>
#include <span>
#include <vector>

namespace gsscoop::core
{

inline constexpr ActionId k_action_serve = 1;

// The action's entity is the host customer.
struct ServeArgs
{
    NetId station{k_no_entity}; // the register or pump the client serves it at
    bool serving{};             // true: the checkout started; false: it stopped without a result
};

Bytes encode_serve(const ServeArgs& args);
std::optional<ServeArgs> decode_serve(std::span<const std::uint8_t> data);

class ServeClaims
{
  public:
    struct Claim
    {
        PlayerId player{k_no_player};
        NetId station{k_no_entity};
    };

    // False if another player is serving the customer. The same player claiming again updates the station.
    bool claim(PlayerId player, NetId customer, NetId station);
    // True if the player held it and it is now free.
    bool release(PlayerId player, NetId customer);
    // The customer was paid for or is gone.
    void forget(NetId customer) { m_claims.erase(customer); }
    // True if nobody claimed the customer or the player did, so a result from the player may finish it.
    bool may_finish(PlayerId player, NetId customer) const;
    // Frees everything a leaving player held and returns those customers.
    std::vector<NetId> release_all(PlayerId player);

    const Claim* find(NetId customer) const;
    const std::map<NetId, Claim>& all() const { return m_claims; }
    void clear() { m_claims.clear(); }

  private:
    std::map<NetId, Claim> m_claims;
};

struct ServeChange
{
    NetId customer{k_no_entity};
    NetId station{k_no_entity};
    bool serving{};
};

// Client side: turns "which host customers is this player serving right now" into Serve changes.
class ServeTracker
{
  public:
    // serving: customer -> station, this frame. paid: customers whose result went to the host; they need
    // no stop, since the result finishes them, and are never started again.
    void update(const std::map<NetId, NetId>& serving, const std::set<NetId>& paid);
    std::vector<ServeChange> take();
    void clear();

  private:
    std::map<NetId, NetId> m_serving;
    std::vector<ServeChange> m_changes;
};

} // namespace gsscoop::core
