#pragma once
#include "core/Types.h"
#include "EchoGuard.h"
#include "StockSync.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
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
        std::vector<StockChange> local; // changed here since the last poll; the host still needs them
        bool done{true};                // false: an item couldn't be set, so the counts stay pending
        std::size_t held{};             // counts kept back because a newer change here is still unanswered
    };

    void reset();

    // client, from the host: every item (anything not listed goes) or just one
    void set_contents(NetId store, StockCounts counts);
    // answers: the change made here that this count answers (answered_here), or 0
    void set_stock(NetId store, const std::string& item, std::int32_t amount, std::uint32_t answers);
    bool has_fresh() const { return !m_fresh.empty(); }
    std::size_t waiting() const { return m_pending.size(); }
    // Stores with counts waiting: all of them, or only those the host updated since the last call.
    std::vector<NetId> take_due(bool all);
    // Applies the store's waiting counts to a game that holds current. A single count waits while the host
    // still owes the answer to this machine's newest change to that item; full contents never wait.
    Applied apply(NetId store, const StockCounts& current, const SetFn& set, double now);
    // client: a change made here goes to the host under the returned number, and the host answers with the
    // count the item ended at
    std::uint32_t sent(NetId store, const std::string& item, double now);
    // Forgets every store that listed() named on an earlier call and no longer does, such as a shelf that
    // was removed, and returns them. A store never named is kept: its entity may not be known here yet.
    std::vector<NetId> drop_unlisted(const std::function<bool(NetId)>& listed);

    // A poll's reading; the first one of a store is its baseline.
    std::vector<StockChange> observe(NetId store, const StockCounts& counts) { return m_sync.observe(store, counts); }
    void set_known(NetId store, const std::string& item, std::int32_t amount) { m_sync.set_known(store, item, amount); }
    bool has_baseline(NetId store) const { return m_sync.has_baseline(store); }
    std::int32_t known(NetId store, const std::string& item) const { return m_sync.known(store, item); }
    std::vector<std::string> known_items(NetId store) const { return m_sync.known_items(store); }
    const StockCounts* known_counts(NetId store) const { return m_sync.known_counts(store); }
    const std::map<NetId, StockCounts>& known_all() const { return m_sync.all(); }

    // host: the count a client's delta asks for, kept within what a count can hold
    static std::int32_t target(std::int32_t current, std::int32_t delta);

    // For the state dump: each store's known counts, then the counts still waiting to be applied.
    std::vector<std::string> describe(std::string_view store_name) const;

  private:
    struct Pending
    {
        bool full{};
        StockCounts counts;
    };

    bool newer_here(NetId store, const std::string& item, const std::vector<StockChange>& local, double now) const;
    void forget_echoes(NetId store);

    StockSync m_sync;
    std::map<NetId, Pending> m_pending;
    std::set<NetId> m_fresh;
    std::map<std::pair<NetId, std::string>, EchoGuard> m_echo;
    ChangeSeq m_seq;
    std::set<NetId> m_listed;
};

// Gains this machine's game is about to make that the host counts itself, such as a delivery pallet the
// host puts into the warehouse when the carrier drops it. They are taken out of what this machine reports.
class ExpectedGains
{
  public:
    void expect(const StockCounts& counts);
    // Takes the expected part out of positive changes and drops changes left at 0; returns what it took.
    StockCounts absorb(std::vector<StockChange>& changes);
    // What never showed up; forgets it.
    StockCounts take_left();
    bool empty() const { return m_left.empty(); }
    const StockCounts& left() const { return m_left; }
    void clear() { m_left.clear(); }

  private:
    StockCounts m_left;
};

} // namespace gsscoop::core
