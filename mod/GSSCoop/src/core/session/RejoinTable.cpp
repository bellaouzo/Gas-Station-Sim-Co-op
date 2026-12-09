#include "RejoinTable.h"

#include <algorithm>
#include <utility>

namespace gsscoop::core
{

void RejoinTable::hold(Slot slot)
{
    release(slot.id);
    m_slots.push_back(std::move(slot));
}

std::optional<RejoinTable::Slot> RejoinTable::claim(std::uint64_t token, double now)
{
    if (token == 0)
    {
        return std::nullopt;
    }
    const auto it = std::find_if(m_slots.begin(), m_slots.end(), [&](const Slot& s) { return s.token == token; });
    if (it == m_slots.end() || now > it->deadline)
    {
        return std::nullopt;
    }
    Slot slot = std::move(*it);
    m_slots.erase(it);
    return slot;
}

std::vector<RejoinTable::Slot> RejoinTable::expire(double now)
{
    std::vector<Slot> gone;
    std::vector<Slot> kept;
    for (auto& s : m_slots)
    {
        (now > s.deadline ? gone : kept).push_back(std::move(s));
    }
    m_slots = std::move(kept);
    return gone;
}

std::optional<RejoinTable::Slot> RejoinTable::drop_oldest()
{
    const auto it = std::min_element(m_slots.begin(), m_slots.end(),
                                     [](const Slot& a, const Slot& b) { return a.deadline < b.deadline; });
    if (it == m_slots.end())
    {
        return std::nullopt;
    }
    Slot slot = std::move(*it);
    m_slots.erase(it);
    return slot;
}

bool RejoinTable::release(PlayerId id)
{
    return std::erase_if(m_slots, [&](const Slot& s) { return s.id == id; }) > 0;
}

bool RejoinTable::reserved(PlayerId id) const
{
    return std::any_of(m_slots.begin(), m_slots.end(), [&](const Slot& s) { return s.id == id; });
}

} // namespace gsscoop::core
