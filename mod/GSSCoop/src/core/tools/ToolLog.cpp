#include "ToolLog.h"

#include <algorithm>
#include <format>

namespace gsscoop::core
{

const char* amount_label(GiveAmount amount)
{
    switch (amount)
    {
    case GiveAmount::One:
        return "x1";
    case GiveAmount::Ten:
        return "x10";
    case GiveAmount::Hundred:
        return "x100";
    case GiveAmount::Max:
        return "Max";
    }
    return "";
}

const char* amount_suffix(GiveAmount amount)
{
    return amount == GiveAmount::Max ? "max" : amount_label(amount);
}

std::int64_t amount_count(GiveAmount amount, std::int64_t most)
{
    switch (amount)
    {
    case GiveAmount::One:
        return 1;
    case GiveAmount::Ten:
        return 10;
    case GiveAmount::Hundred:
        return 100;
    case GiveAmount::Max:
        return std::max<std::int64_t>(most, 0);
    }
    return 0;
}

std::int32_t raised_level(GiveAmount amount, std::int32_t current, std::int32_t top)
{
    if (current >= top)
    {
        return current;
    }
    const auto steps = amount_count(amount, top - current);
    return static_cast<std::int32_t>(std::min<std::int64_t>(std::int64_t{current} + steps, top));
}

RaiseOutcome raise_outcome(const std::string& name, std::int32_t from, std::int32_t reached, std::int32_t top,
                           std::size_t maps)
{
    const std::string head = std::format("{} raised to level {} of {}", name, reached, top);
    if (from <= 0 && maps == 0)
    {
        return {false, head + ", but no maps were loaded, so the building has nothing to show"};
    }
    return {true, head + std::format("; loaded {} map{}", maps, maps == 1 ? "" : "s")};
}

std::uint32_t ToolLog::add(std::string time, std::string text, std::optional<UndoStep> undo)
{
    Item item;
    item.entry.id = m_next_id++;
    item.entry.time = std::move(time);
    item.entry.text = std::move(text);
    item.entry.can_undo = undo.has_value();
    item.undo = std::move(undo);
    m_items.push_front(std::move(item));
    if (m_items.size() > k_max_entries)
    {
        m_items.pop_back();
    }
    return m_items.front().entry.id;
}

std::optional<UndoStep> ToolLog::take_undo(std::uint32_t id)
{
    for (auto& item : m_items)
    {
        if (item.entry.id != id)
        {
            continue;
        }
        if (!item.undo || item.entry.undone)
        {
            return std::nullopt;
        }
        item.entry.undone = true;
        item.entry.can_undo = false;
        return std::exchange(item.undo, std::nullopt);
    }
    return std::nullopt;
}

std::vector<ToolLogEntry> ToolLog::entries() const
{
    std::vector<ToolLogEntry> out;
    out.reserve(m_items.size());
    for (const auto& item : m_items)
    {
        out.push_back(item.entry);
    }
    return out;
}

} // namespace gsscoop::core
