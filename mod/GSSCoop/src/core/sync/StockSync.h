#pragma once
#include "core/Types.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gsscoop::core
{

struct StockChange
{
    std::string item;
    std::int32_t delta{};
    std::int32_t amount{};
};

using StockCounts = std::map<std::string, std::int32_t>;

// Spots shelf changes by comparing readings with the last known counts, the same way MoneySync does for
// the wallet: restocking, hand placement and customers all change shelves, most of it without a hookable call.
class StockSync
{
  public:
    // The first reading of a shelf is its baseline. Known items missing from a reading count as 0.
    std::vector<StockChange> observe(NetId shelf, const StockCounts& counts);
    void set_known(NetId shelf, const std::string& item, std::int32_t amount);
    bool has_baseline(NetId shelf) const { return m_known.contains(shelf); }
    std::int32_t known(NetId shelf, const std::string& item) const;
    std::vector<std::string> known_items(NetId shelf) const;
    // The known counts of one shelf, or null before its baseline. Good until the next non-const call.
    const StockCounts* known_counts(NetId shelf) const;
    const std::map<NetId, StockCounts>& all() const { return m_known; }
    void forget(NetId shelf) { m_known.erase(shelf); }
    void reset() { m_known.clear(); }

  private:
    std::map<NetId, StockCounts> m_known;
};

} // namespace gsscoop::core
