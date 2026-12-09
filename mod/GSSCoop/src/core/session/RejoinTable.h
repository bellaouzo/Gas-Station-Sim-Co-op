#pragma once
// Host: the player ids kept for clients whose connection dropped, until they come back or the grace runs out.
#include "core/Types.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::core
{

inline constexpr double k_rejoin_grace = 300.0;

class RejoinTable
{
  public:
    struct Slot
    {
        std::uint64_t token{};
        PlayerId id{k_no_player};
        std::string name;
        double deadline{};
    };

    void hold(Slot slot);
    // the slot for this token, removed; nullopt for 0, an unknown token or one past its deadline
    std::optional<Slot> claim(std::uint64_t token, double now);
    // removes and returns the slots past their deadline
    std::vector<Slot> expire(double now);
    // removes the slot with the earliest deadline, to make room for a new player
    std::optional<Slot> drop_oldest();
    bool release(PlayerId id);
    bool reserved(PlayerId id) const;
    const std::vector<Slot>& slots() const { return m_slots; }

  private:
    std::vector<Slot> m_slots;
};

} // namespace gsscoop::core
