#pragma once
// What the overlay and the panel show. Not thread safe: the game layer copies it under its own lock.
#include "Types.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gsscoop::core
{

class UiState
{
  public:
    enum class Mode
    {
        Off,
        Hosting,
        Joining,
        Connected,
        Ended,
    };

    enum class TransportKind
    {
        Enet,
        Steam,
    };

    static constexpr std::size_t k_max_toasts = 4;
    static constexpr double k_toast_seconds = 5.0;

    // detail is the address while joining and the reason once ended; unused otherwise
    void set_status(Mode mode, TransportKind kind, int players, std::string_view detail);
    std::string status_line() const;
    Mode mode() const { return m_mode; }

    void toast(std::string text, double now);
    std::vector<std::string> visible_toasts(double now) const;

    void set_players(std::vector<PlayerView> players) { m_players = std::move(players); }
    const std::vector<PlayerView>& players() const { return m_players; }

  private:
    struct Toast
    {
        std::string text;
        double shown_at{};
    };

    Mode m_mode{Mode::Off};
    TransportKind m_kind{TransportKind::Enet};
    int m_player_count{};
    std::string m_detail;
    std::vector<Toast> m_toasts;  // oldest first
    std::vector<PlayerView> m_players;
};

} // namespace gsscoop::core
