#pragma once
// The give amount picker, the Host tools log and what can be undone.
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gsscoop::core
{

enum class GiveAmount
{
    One,
    Ten,
    Hundred,
    Max,
};

// "x10" or "Max", for the picker
const char* amount_label(GiveAmount amount);
// "x10" or "max", after a verb
const char* amount_suffix(GiveAmount amount);
// How many: the picked count, or most for Max. Never below 0.
std::int64_t amount_count(GiveAmount amount, std::int64_t most);
// A level after stepping up from current by the amount, never above top.
std::int32_t raised_level(GiveAmount amount, std::int32_t current, std::int32_t top);

// The result line for a building raised from level from to level reached of top, once its levels have been
// stepped. maps is how many maps the game bought on the way. A building that was at level 0 and got no maps
// has nothing to show, which counts as a failure.
struct RaiseOutcome
{
    bool ok{};
    std::string text;
};
RaiseOutcome raise_outcome(const std::string& name, std::int32_t from, std::int32_t reached, std::int32_t top,
                           std::size_t maps);

// What the game thread runs to take an action back.
struct UndoStep
{
    enum class Kind
    {
        Money, // remove amount dollars
        Fuel,  // remove amount litres from the station tank
        Stock, // remove each item's count from the warehouse
    };
    Kind kind{Kind::Money};
    double amount{};
    std::vector<std::pair<std::string, std::int32_t>> stock;
};

struct ToolLogEntry
{
    std::uint32_t id{};
    std::string time; // "14:02"
    std::string text;
    bool can_undo{};
    bool undone{};
};

class ToolLog
{
  public:
    static constexpr std::size_t k_max_entries = 40;

    std::uint32_t add(std::string time, std::string text, std::optional<UndoStep> undo = std::nullopt);
    // The step to run, once; nullopt if the entry is gone, was undone or has nothing to undo.
    std::optional<UndoStep> take_undo(std::uint32_t id);
    // newest first
    std::vector<ToolLogEntry> entries() const;

  private:
    struct Item
    {
        ToolLogEntry entry;
        std::optional<UndoStep> undo;
    };
    std::deque<Item> m_items; // newest first
    std::uint32_t m_next_id{1};
};

} // namespace gsscoop::core
