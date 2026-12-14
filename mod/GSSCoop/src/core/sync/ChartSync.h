#pragma once
// The PC economy charts (docs/systems/stats.md): which entries the host sends, and how a client puts the
// host's entries into its own chart.
#include "core/protocol/StatMessages.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

// One chart entry as a scan reads it. Every add to an entry moves its total, so the total says when the
// entry changed without exporting it.
struct ChartKey
{
    std::string key;
    float total{};
};
using ChartScan = std::vector<ChartKey>;

// The messages for one entry's text, split into parts.
std::vector<EconomyDayMsg> split_chart_entry(const std::string& key, std::string_view text);

// A whole map as Unreal export text: ((\"key\",value),...), in the order given.
std::string chart_map_text(const std::vector<std::pair<std::string, const std::string*>>& entries);

// Host: what changed since the last scan. The first scan is the baseline.
class ChartSource
{
  public:
    struct Changes
    {
        std::vector<std::string> entries;
        bool keys_changed{};
    };

    Changes scan(const ChartScan& scan);
    const std::vector<std::string>& keys() const { return m_keys; }
    void reset();

  private:
    std::vector<std::string> m_keys;
    std::map<std::string, std::uint32_t, std::less<>> m_totals;
    bool m_started{};
};

// Client: the host's entries, and what to write into the local chart so it matches them.
class ChartReplica
{
  public:
    struct Plan
    {
        bool rebuild{}; // write the whole map
        std::vector<std::string> entries;
        bool empty() const { return !rebuild && entries.empty(); }
    };

    void on_keys(const std::vector<std::string>& keys);
    // true when this part finished an entry
    bool on_part(const EconomyDayMsg& m);

    bool has_keys() const { return m_have_keys; }
    // every listed key has its whole text
    bool complete() const;
    std::size_t entry_count() const { return m_keys.size(); }
    const std::vector<std::string>& keys() const { return m_keys; }

    // What to write, given the local chart. Entries are only written in place before every text is here,
    // so the local chart keeps what it loaded from the save until the host's history has arrived.
    Plan plan(const ChartScan& local) const;
    std::string map_text() const;
    const std::string* text(std::string_view key) const;

    // After writing: what the local chart reads now. False if a rebuild didn't give the host's keys; the
    // replica then waits for the host's next change instead of trying again every poll.
    bool applied(const Plan& plan, const ChartScan& local);
    // Client: keep what the local game added to this entry until the host's next text for it, which has
    // the addition in it once the host has counted it.
    void accept_local(std::string_view key, float total);
    void reset();

  private:
    struct Entry
    {
        std::string text;
        std::string building;
        std::uint8_t next_part{};
        bool whole{};
        bool dirty{};
        bool broken{}; // a part went missing; wait for part 0
        std::optional<std::uint32_t> applied_total;
    };

    bool same_keys(const ChartScan& local) const;

    std::vector<std::string> m_keys;
    std::map<std::string, Entry, std::less<>> m_entries;
    bool m_have_keys{};
    bool m_held{};
};

} // namespace gsscoop::core
