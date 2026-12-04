#pragma once
#include "StockSync.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace gsscoop::core
{

// Item counts the host owns and every machine changes (shelves, the warehouse), per store. Both sides poll
// the game and report what changed; a client keeps the host's latest counts until its game takes them.
class StockReplica
{
  public:
    // Sets one item in the game; the count it ended at, or nullopt if it couldn't.
    using SetFn = std::function<std::optional<std::int32_t>(const std::string& item, std::int32_t target)>;

    struct Applied
    {
        std::vector<StockChange> local;  // changed here since the last poll; the host still needs them
        bool done{true};                 // false: an item couldn't be set, so the counts stay pending
    };

    void reset();

    // client, from the host: every item (anything not listed goes) or just one
    void set_contents(NetId store, StockCounts counts);
    void set_stock(NetId store, const std::string& item, std::int32_t amount);
    bool has_fresh() const { return !m_fresh.empty(); }
    std::size_t waiting() const { return m_pending.size(); }
    // Stores with counts waiting: all of them, or only those the host updated since the last call.
    std::vector<NetId> take_due(bool all);
    // Applies the store's waiting counts to a game that holds current.
    Applied apply(NetId store, const StockCounts& current, const SetFn& set);

    // A poll's reading; the first one of a store is its baseline.
    std::vector<StockChange> observe(NetId store, const StockCounts& counts) { return m_sync.observe(store, counts); }
    void set_known(NetId store, const std::string& item, std::int32_t amount) { m_sync.set_known(store, item, amount); }
    bool has_baseline(NetId store) const { return m_sync.has_baseline(store); }
    std::int32_t known(NetId store, const std::string& item) const { return m_sync.known(store, item); }
    std::vector<std::string> known_items(NetId store) const { return m_sync.known_items(store); }

    // host: the count a client's delta asks for, kept within what a count can hold
    static std::int32_t target(std::int32_t current, std::int32_t delta);

  private:
    struct Pending
    {
        bool full{};
        StockCounts counts;
    };

    StockSync m_sync;
    std::map<NetId, Pending> m_pending;
    std::set<NetId> m_fresh;
};

} // namespace gsscoop::core
