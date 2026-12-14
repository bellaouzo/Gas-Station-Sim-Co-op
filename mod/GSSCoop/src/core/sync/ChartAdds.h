#pragma once
// A client's own additions to the PC economy charts (docs/systems/stats.md). The client compares an entry
// with what it held when the host's text was written in and sends the growth; the host adds that growth
// to its own entry. Both work on the entries' export text, so the game's own rules for an add (yield
// type, value bonus, grouping) are applied once, on the machine that earned or spent.
#include "ChartSync.h"
#include "core/protocol/StatMessages.h"
#include "core/Types.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gsscoop::core
{

// FEconomyDayInfo.TotalValue, FDetailedEconomyDayInfo.Value / Amount, FDetailedTypeInfo.Value / Amount,
// FDetailedItemInfo.TotalValue / TotalAmount. Every other field says whose sum it is.
bool is_chart_sum(std::string_view field);

// any one sum a client may add at once
inline constexpr double k_max_chart_add = 1e7;

struct ChartDelta
{
    bool ok{};
    std::string text; // empty: nothing grew
    double total{};   // the entry's TotalValue growth
};

// The growth from before to now as an entry text holding only what changed. An empty before is an entry
// that is new here.
ChartDelta chart_delta(std::string_view before, std::string_view now);

struct ChartSum
{
    std::string text;
    double total{}; // the delta's TotalValue
};

// The entry with a delta added; an empty entry is one the chart doesn't have yet. nullopt if either text
// doesn't read or a sum is not a number in range.
std::optional<ChartSum> chart_add(std::string_view entry, std::string_view delta);

// A whole map's export text with one more entry at the end.
std::string chart_map_append(std::string_view map_text, std::string_view key, std::string_view entry);

std::vector<EconomyAddMsg> split_chart_add(const std::string& key, std::string_view text);

// Client: what each local entry held when the host's text was written in or its growth was sent.
class ChartForward
{
  public:
    void based(const std::string& key, std::string text, float total);
    const std::string* base(std::string_view key) const;
    // entries whose total moved since, and entries with no base yet
    std::vector<std::string> moved(const ChartScan& local) const;
    // forgets the entries the chart no longer has
    void prune(const ChartScan& local);
    std::size_t size() const { return m_bases.size(); }
    void reset() { m_bases.clear(); }

  private:
    struct Base
    {
        std::string text;
        std::uint32_t total{};
    };
    std::map<std::string, Base, std::less<>> m_bases;
};

// Host: the parts of each client's additions, joined again.
class ChartAddInbox
{
  public:
    struct Done
    {
        std::string key;
        std::string text;
    };

    std::optional<Done> on_part(PlayerId from, const EconomyAddMsg& m);
    void drop(PlayerId player);
    void reset() { m_building.clear(); }
    std::size_t pending() const { return m_building.size(); }

  private:
    struct Building
    {
        std::string text;
        std::uint8_t next{};
        bool broken{}; // a part went missing; wait for part 0
    };
    std::map<std::pair<PlayerId, std::string>, Building> m_building;
};

} // namespace gsscoop::core
