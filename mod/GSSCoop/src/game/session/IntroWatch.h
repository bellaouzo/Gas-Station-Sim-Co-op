#pragma once
// Follows the new-game intro of the world this player is in (core::IntroState) through DemoMapka's level
// script and the player's wake-up. Game thread only.
#include "core/session/IntroState.h"

#include <optional>
#include <string_view>

namespace gsscoop::game
{

class HookRegistry;

class IntroWatch
{
  public:
    void install(HookRegistry& hooks);
    void on_load_map();
    // Every tick. map is the short world name; from_save: the world was loaded from a save slot.
    void tick(double now, std::string_view map, bool has_pawn, bool from_save, std::optional<bool> game_loading);

    const core::IntroState& state() const { return m_state; }
    bool running() const { return m_state.running(); }

  private:
    void log_phase(double now);

    core::IntroState m_state;
    core::IntroState::Phase m_logged{core::IntroState::Phase::None};
    double m_started_at{};
};

} // namespace gsscoop::game
