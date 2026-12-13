#pragma once
// Delivery trucks, their pallet and client orders (docs/systems/orders.md). The host decides who carries
// each truck's pallet and tracks what clients were told; clients keep the host's truck states.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/DeliveryMessages.h"
#include "core/protocol/StockMessages.h"
#include "core/Types.h"
#include "StockSync.h"
#include "StreamSettle.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace gsscoop::core
{

inline constexpr ActionId k_action_take_pallet = 20;

struct TruckState
{
    std::uint8_t flags{};
    StockCounts cargo; // positive amounts only

    bool operator==(const TruckState&) const = default;
};

DeliveryTruckMsg truck_msg(NetId truck, const TruckState& state);
TruckState truck_state(const DeliveryTruckMsg& msg);
StockCounts counts_of(const std::vector<ShelfItem>& items);
std::vector<ShelfItem> items_of(const StockCounts& counts);
std::int32_t total(const StockCounts& counts);
// What `after` holds more of than `before`.
StockCounts gained(const StockCounts& before, const StockCounts& after);
// The part of `wanted` that `available` still has.
StockCounts overlap(const StockCounts& wanted, const StockCounts& available);

class DeliveryHost
{
  public:
    // The message to broadcast when the truck differs from what clients last got.
    std::optional<DeliveryTruckMsg> observe(NetId truck, const TruckState& state);
    // Every known truck missing from `live` is gone; returns the messages saying so.
    std::vector<DeliveryTruckMsg> drop_missing(const std::set<NetId>& live);
    std::vector<DeliveryTruckMsg> snapshot() const;

    // First request wins: only a truck with goods and no carrier yet is granted.
    bool grant(NetId truck, PlayerId player, const StockCounts& cargo);
    PlayerId carrier(NetId truck) const;
    // The carrier's pallet is gone; returns its goods, which the host places itself (into the warehouse if
    // dropped, else back on the truck). Nullopt if the player holds no pallet of that truck, so the goods
    // are placed once whether this or release_all comes first.
    std::optional<StockCounts> finish(NetId truck, PlayerId player);
    // A leaving player's pallets; the host places their goods itself.
    std::vector<StockCounts> release_all(PlayerId player);
    // Every pallet still carried, when the session ends.
    std::vector<StockCounts> release_everyone();
    std::size_t carried() const { return m_grants.size(); }
    void clear();

  private:
    struct Grant
    {
        PlayerId player{k_no_player};
        StockCounts cargo;
    };

    std::map<NetId, TruckState> m_sent;
    std::map<NetId, Grant> m_grants;
};

class DeliveryClient
{
  public:
    void on_state(const DeliveryTruckMsg& msg);
    const TruckState* find(NetId truck) const;
    const std::map<NetId, TruckState>& trucks() const { return m_trucks; }
    // The game takes one products delivery at a time.
    bool truck_on_road() const { return !m_trucks.empty(); }
    void clear() { m_trucks.clear(); }

  private:
    std::map<NetId, TruckState> m_trucks;
};

// Host: client orders put into the pending order, where the next truck takes them along. What is still
// there when the order is due goes straight into the warehouse.
class HeldOrders
{
  public:
    struct Order
    {
        PlayerId player{k_no_player};
        StockCounts items;
        double due{};
    };

    void add(PlayerId player, const StockCounts& items, double due);
    std::vector<Order> take_due(double now);
    std::size_t size() const { return m_orders.size(); }
    void clear() { m_orders.clear(); }

  private:
    std::vector<Order> m_orders;
};

// The carrier's side of PalletCarry: says when the local player starts or stops carrying a pallet, and
// sends the pallet's offset again once it moved enough (it follows the camera), at most every interval.
// The moves go out unreliable; once they stop the offset is sent once more.
class CarryReporter
{
  public:
    static constexpr double k_interval = 0.25;
    static constexpr float k_move_cm = 15.f;
    static constexpr float k_turn_deg = 10.f;

    std::optional<PalletCarryMsg> next(const PalletCarryMsg& state, double now);
    // The channel for the message next() just returned.
    Channel channel() const { return m_channel; }
    void reset();

  private:
    PalletCarryMsg m_sent;
    double m_next{};
    StreamSettle m_stream;
    Channel m_channel{Channel::Reliable};
    std::uint32_t m_seq{}; // never reset: the other machines keep the last number they saw
};

// True when b differs from a in more than where the pallet sits.
bool carry_event(const PalletCarryMsg& a, const PalletCarryMsg& b);

// Host: who carries a pallet now, for joiners.
class CarryBoard
{
  public:
    // A message saying the player stopped carrying clears its entry.
    void set(PlayerId player, const PalletCarryMsg& msg);
    void remove(PlayerId player) { m_carrying.erase(player); }
    // Null when the player carries nothing.
    const PalletCarryMsg* find(PlayerId player) const;
    // Each with sender set.
    std::vector<PalletCarryMsg> snapshot() const;
    void clear() { m_carrying.clear(); }

  private:
    std::map<PlayerId, PalletCarryMsg> m_carrying;
};

} // namespace gsscoop::core
