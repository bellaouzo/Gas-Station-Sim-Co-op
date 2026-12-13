#pragma once
#include "core/protocol/StatMessages.h"
#include "core/Types.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace gsscoop::core
{

// A StatKeeper's counts by EGSS_Stat; empty for a stat it doesn't keep.
using StatValues = std::array<std::optional<float>, k_stat_count>;

std::string_view stat_name(std::uint8_t stat);
// Counted for the whole station on every machine (money, popularity, days), so never credited to one player.
bool station_stat(std::uint8_t stat);
// What to write before StatKeeper:AddValue so the count is back at `current` after it. AddValue skips
// MONEY_EARNED at or below 0 and sets POPULARITY_LEVEL from the game state instead of adding.
float held_value(std::uint8_t stat, float amount, float current);

// Host: the personal stats its game adds while it applies a serve another player made. They are credited
// to that player and the host's own counts are put back (docs/systems/stats.md). Work several players
// shared (a garage job) is credited in full to each of them; with `host_keeps` the host counts it too.
class StatCreditBook
{
  public:
    struct Closed
    {
        std::vector<PlayerId> players;
        bool host_keeps{};
        std::vector<StatCreditMsg> credits;
        std::vector<std::pair<std::uint8_t, float>> restore; // counts to write back
    };

    // False if one is already open, or no player is given.
    bool open(PlayerId player, const StatValues& before) { return open(std::vector<PlayerId>{player}, false, before); }
    bool open(std::vector<PlayerId> players, bool host_keeps, const StatValues& before);
    bool is_open() const { return m_open; }
    // The first player credited, k_no_player when closed.
    PlayerId player() const { return m_open ? m_players.front() : k_no_player; }
    // An AddValue the hook saw while open. True if the host's count must be held (lowered first), which is
    // when it is credited and the host doesn't keep it.
    bool on_add(std::uint8_t stat, float amount);
    // The hooked adds, plus whatever else raised a count while open (natives the hook can't see).
    Closed close(const StatValues& after);

  private:
    bool m_open{};
    bool m_host_keeps{};
    std::vector<PlayerId> m_players;
    StatValues m_before{};
    std::array<float, k_stat_count> m_hooked{};
};

} // namespace gsscoop::core
