#include "ThiefSync.h"

#include <utility>

namespace gsscoop::core
{

std::optional<ThiefLootMsg> thief_loot(const std::vector<ThiefItem>& listed)
{
    ThiefLootMsg note;
    for (const ThiefItem& item : listed)
    {
        if (item.valid() && note.items.size() < k_max_thief_items)
        {
            note.items.push_back(item);
        }
    }
    if (note.items.empty())
    {
        return std::nullopt;
    }
    return note;
}

std::int64_t thief_total(const ThiefLootMsg& note)
{
    std::int64_t total = 0;
    for (const ThiefItem& item : note.items)
    {
        total += item.amount;
    }
    return total;
}

bool ThiefNotes::push(const ThiefLootMsg& note, double now)
{
    if (!note.valid() || m_notes.size() >= k_max_thief_notes)
    {
        ++m_dropped;
        return false;
    }
    m_notes.push_back({note, now});
    return true;
}

std::optional<ThiefLootMsg> ThiefNotes::take(double now, bool player_free, bool note_open)
{
    while (!m_notes.empty() && now - m_notes.front().at > k_thief_note_wait)
    {
        m_notes.pop_front();
        ++m_dropped;
    }
    if (m_notes.empty() || !player_free || note_open)
    {
        return std::nullopt;
    }
    ThiefLootMsg note = std::move(m_notes.front().msg);
    m_notes.pop_front();
    return note;
}

void ThiefNotes::clear()
{
    m_notes.clear();
    m_dropped = 0;
}

} // namespace gsscoop::core
