#pragma once
// The new-game intro of the world this player is in: DemoMapka's cutscene, the wake-up after it, and
// CreateUI's StartGame 8 s after the cutscene ends (docs/systems/save.md, "New game and the intro").
#include <cstdint>
#include <optional>

namespace gsscoop::core
{

class IntroState
{
  public:
    enum class Phase
    {
        None,
        Running,  // the cutscene plays
        WakingUp, // the cutscene ended; the player wakes up and CreateUI follows
        Done,
    };

    static constexpr double k_sequence_seconds = 55.5;
    static constexpr double k_create_ui_delay = 8.0;
    // Past these the hook that ends the phase is taken to be missed, and the intro to be over.
    static constexpr double k_running_limit = 150.0;
    static constexpr double k_waking_limit = 30.0;
    // From StartGame to the host's first save of the new world, so the first quest has started.
    static constexpr double k_save_delay = 2.0;
    static constexpr double k_fresh_seconds = 30.0;

    void on_map_load();
    // The first tick with the player in a world. from_save: the game loaded a save slot for it.
    // game_loading: GSSGameInstance.bIsGameLoading, if it could be read. intro_map: the level has the intro.
    void on_world_seen(bool intro_map, bool from_save, std::optional<bool> game_loading, double now);
    // DemoMapka:ReceiveBeginPlay, which starts the intro when the game is not loading a save.
    void on_begin_play(bool game_loading, double now);
    void on_sequence_finished(double now);
    void on_game_started(double now);
    // True when it just gave up waiting for a hook.
    bool tick(double now);

    Phase phase() const { return m_phase; }
    bool seen() const { return m_seen; }
    // The cutscene or the wake-up: a load now would cut it off.
    bool running() const { return m_phase == Phase::Running || m_phase == Phase::WakingUp; }
    bool new_game() const { return m_new_game; }
    // Host: a world request waits, since the intro runs or the save after it is not due yet.
    bool holds_world(double now) const;
    // A new game whose intro ended less than k_fresh_seconds ago.
    bool fresh(double now) const;
    // About how long holds_world() stays true; 0 when it is false.
    std::uint16_t seconds_left(double now) const;

  private:
    void enter(Phase phase, double now);

    Phase m_phase{Phase::None};
    bool m_seen{};
    bool m_new_game{};
    double m_since{};
    std::optional<double> m_ended_at; // when a new game's intro ended
};

} // namespace gsscoop::core
