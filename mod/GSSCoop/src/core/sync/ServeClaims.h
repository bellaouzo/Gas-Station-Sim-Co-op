#pragma once
// Which client serves which host customer (the Serve action, docs/protocol.md "Actions"). A client
// asks when its checkout of a host customer starts and says when it stops without a result; the host
// keeps the record here and marks the customer as served in its own game.
#include "core/protocol/Protocol.h"

#include <map>
#include <optional>
#include <span>
#include <vector>

namespace gsscoop::core
{

inline constexpr ActionId k_action_serve = 1;

// The action's entity is the host customer.
struct ServeArgs
{
    NetId station{k_no_entity};  // the register or pump the client serves it at
    bool serving{};              // true: the checkout started; false: it stopped without a result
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
    // Frees everything a leaving player held and returns those customers.
    std::vector<NetId> release_all(PlayerId player);

    const Claim* find(NetId customer) const;
    const std::map<NetId, Claim>& all() const { return m_claims; }
    void clear() { m_claims.clear(); }

  private:
    std::map<NetId, Claim> m_claims;
};

} // namespace gsscoop::core
