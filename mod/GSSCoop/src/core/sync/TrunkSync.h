#pragma once
// Car trunks (docs/systems/customers.md, "Implemented: trunk loot"). The host rolls every trunk and decides
// who loots it; clients show the host's trunks on their replica cars and ask before looting one.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/TrunkMessages.h"
#include "core/Types.h"

#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace gsscoop::core
{

// A client opened a replica's trunk; the entity is the car's id, or a level trunk's entity id. Accepted once
// per trunk. For a level trunk the reply carries encode_level_loot.
inline constexpr ActionId k_action_trunk_loot = 80;
// A client's lockpicking changed a replica's lock; the entity is the car's id, args from encode_trunk_lock.
inline constexpr ActionId k_action_trunk_lock = 81;
// A client's pick failed on a replica's trunk (OpenMask with Opened false), or it left the lockpick minigame
// and the minigame emptied the trunk's items; the entity is as for k_action_trunk_loot, args from
// encode_trunk_fail. The host does the same to its trunk.
inline constexpr ActionId k_action_trunk_fail = 82;

struct TrunkLock
{
    std::int32_t picks{};
    bool locked{};

    bool operator==(const TrunkLock&) const = default;
};

Bytes encode_trunk_lock(const TrunkLock& lock);
std::optional<TrunkLock> decode_trunk_lock(std::span<const std::uint8_t> data);

struct TrunkFail
{
    bool items_cleared{}; // the lockpick minigame empties a car trunk's items whenever it is left
    bool quit{};          // the minigame was left with picks to spare: only the items went

    bool operator==(const TrunkFail&) const = default;
};

Bytes encode_trunk_fail(const TrunkFail& fail);
std::optional<TrunkFail> decode_trunk_fail(std::span<const std::uint8_t> data);
// From the host's trunk as last written onto the replica and the replica as the failed pick left it.
TrunkFail fail_of(const TrunkLootMsg& host, const TrunkLootMsg& replica);

using TrunkFails = std::vector<std::pair<NetId, TrunkFail>>;
// The minigame empties the trunk just before its failed open, so a failure takes the place of that quit.
void queue_fail(TrunkFails& queue, NetId vehicle, const TrunkFail& fail);

TrunkLock lock_of(const TrunkLootMsg& trunk);
bool has_loot(const TrunkLootMsg& trunk);
// The trunk once looted: the lock as it is, nothing inside.
TrunkLootMsg emptied(TrunkLootMsg trunk);
// A client's lockpicking can use up picks and open the lock, never give picks back or lock it again.
TrunkLock merge_lock(const TrunkLock& host, const TrunkLock& reported);

inline constexpr std::size_t k_max_level_loot = 64;

// A level trunk the host opened for a client: the items the game's open gave the host's player, and the
// trunk's cards. Both go to the client's player; the money stays in the shared wallet.
struct LevelLoot
{
    std::vector<TrunkItem> items;
    std::vector<TrunkItem> cards;

    bool operator==(const LevelLoot&) const = default;
};

Bytes encode_level_loot(const LevelLoot& loot);
std::optional<LevelLoot> decode_level_loot(std::span<const std::uint8_t> data);
// What an inventory gained between two readings.
std::vector<TrunkItem> items_gained(const std::map<std::string, std::int32_t>& before,
                                    const std::map<std::string, std::int32_t>& after);

class TrunkHost
{
  public:
    // The message to broadcast when the trunk differs from what clients last got. A looted trunk goes out
    // emptied, whatever the game left in it.
    std::optional<TrunkLootMsg> observe(const TrunkLootMsg& read);
    // Forgets the trunks of cars not in live.
    void keep_only(const std::set<NetId>& live);
    std::vector<TrunkLootMsg> snapshot() const;

    // First one wins: false if the trunk was looted already or holds nothing.
    bool grant(const TrunkLootMsg& current);
    // A level trunk: its open gives loot of its own (the tutorial trunk adds a painting), so only once.
    bool grant_open(NetId trunk);
    // The host's own player opened it.
    void mark_looted(NetId vehicle) { m_looted.insert(vehicle); }
    bool looted(NetId vehicle) const { return m_looted.contains(vehicle); }
    std::size_t size() const { return m_sent.size(); }
    void clear();

  private:
    std::map<NetId, TrunkLootMsg> m_sent;
    std::set<NetId> m_looted;
};

class TrunkClient
{
  public:
    void on_state(const TrunkLootMsg& msg);
    const TrunkLootMsg* find(NetId vehicle) const;
    std::vector<NetId> ids() const;
    // The host's trunk still has to be written onto the replica.
    bool dirty(NetId vehicle) const;
    void written(NetId vehicle);
    // Written again on the next pass (the replica car was spawned anew).
    void rewrite(NetId vehicle);
    void forget(NetId vehicle);

    // A lock read off a written replica: the report to send when it differs from the host's lock, once per
    // change.
    std::optional<TrunkLock> lock_report(NetId vehicle, const TrunkLock& seen);
    // The host's trunk, as it last sent it, has items for the minigame to empty.
    bool has_items(NetId vehicle) const;

    // One loot request per trunk at a time.
    bool begin_ask(NetId vehicle) { return m_asking.insert(vehicle).second; }
    void end_ask(NetId vehicle) { m_asking.erase(vehicle); }
    // The host said yes: the game's own open of this trunk goes through once.
    void allow_open(NetId vehicle) { m_allowed.insert(vehicle); }
    bool take_open(NetId vehicle) { return m_allowed.erase(vehicle) > 0; }

    std::size_t size() const { return m_trunks.size(); }
    void clear();

  private:
    struct Entry
    {
        TrunkLootMsg state;
        bool dirty{true};
        std::optional<TrunkLock> reported;
    };

    std::map<NetId, Entry> m_trunks;
    std::set<NetId> m_asking;
    std::set<NetId> m_allowed;
};

} // namespace gsscoop::core
