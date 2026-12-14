#pragma once
// The warehouse thief (docs/systems/quests.md, "Implemented: the thief's note"). It is no pawn: on the host,
// Event_Thief_C opens WBP_MagazineThief_C, whose StealProducts takes stock from the warehouse and lists it.
// A client never rolls its own (ClientAuthority) and shows the host's list once its player is free.
#include "core/protocol/EventMessages.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace gsscoop::core
{

inline constexpr std::size_t k_max_thief_notes = 4;
inline constexpr double k_thief_note_wait = 600.0; // seconds a note waits for a free player

// Host: the note for what one StealProducts listed; nullopt when it took nothing. Lines that aren't valid,
// and lines past k_max_thief_items, are left out.
std::optional<ThiefLootMsg> thief_loot(const std::vector<ThiefItem>& listed);

std::int64_t thief_total(const ThiefLootMsg& note);

// Client: the host's notes, shown one at a time.
class ThiefNotes
{
  public:
    // False when the queue is full; the note is dropped.
    bool push(const ThiefLootMsg& note, double now);
    // The note to show now: only while the player is free and no note is open. Notes that waited longer
    // than k_thief_note_wait are dropped first.
    std::optional<ThiefLootMsg> take(double now, bool player_free, bool note_open);
    std::size_t waiting() const { return m_notes.size(); }
    std::size_t dropped() const { return m_dropped; }
    void clear();

  private:
    struct Note
    {
        ThiefLootMsg msg;
        double at{};
    };
    std::deque<Note> m_notes;
    std::size_t m_dropped{};
};

} // namespace gsscoop::core
