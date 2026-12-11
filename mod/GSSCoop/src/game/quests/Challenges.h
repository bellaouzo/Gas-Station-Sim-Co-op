#pragma once
// Reads and changes on AQuestChallengeManager, the timed challenges (docs/systems/quests.md,
// "Implemented: challenges"). Game thread only.
#include "core/sync/ChallengeSync.h"

#include <cstdint>
#include <optional>
#include <string_view>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game::challenge
{

bool check_layout(std::string_view system);

// GSSGameState.ChallengeManager, or null.
RC::Unreal::UObject* manager(RC::Unreal::UObject* game_state);
std::optional<core::ChallengeReading> read(RC::Unreal::UObject* manager);

// The countdown to the next post-game challenge (TimeUntilChallenge) and the running one's timer.
float until_next(RC::Unreal::UObject* manager);
bool set_until_next(RC::Unreal::UObject* manager, float seconds);
bool set_time_left(RC::Unreal::UObject* manager, float seconds);
// Empties ActiveChallenge without finishing it.
bool clear(RC::Unreal::UObject* manager);
// StartPostGameChallenge(part), with bPostGameChallengesCanActivate on for the call.
bool start(RC::Unreal::UObject* manager, RC::Unreal::UObject* game_state, const core::ChallengePart& part);
// StatUpdated(stat, delta): counts as the game does and finishes the challenge when it is reached.
bool add(RC::Unreal::UObject* manager, std::uint8_t stat, std::int32_t delta);
// ResetTimeUntilChallenge: a new countdown from the game's own range.
bool reset_countdown(RC::Unreal::UObject* manager);
// SetActorTickEnabled, which the manager's timers need.
void tick_on(RC::Unreal::UObject* manager);
// bPostGameChallengesCanActivate: timed challenges start only after the main game is done.
std::optional<bool> post_game_on(RC::Unreal::UObject* game_state);
bool set_post_game_on(RC::Unreal::UObject* game_state, bool on);

} // namespace gsscoop::game::challenge
