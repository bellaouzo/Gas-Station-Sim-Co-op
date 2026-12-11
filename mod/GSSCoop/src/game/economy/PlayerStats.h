#pragma once
// A character's StatKeeper (AGSSPlayerCharacter.StatKeeper) and its counts. Game thread only.
#include "core/sync/StatCreditBook.h"

#include <cstdint>
#include <string_view>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game::player_stats
{

void check_layout(std::string_view system);
RC::Unreal::UObject* keeper(RC::Unreal::UObject* character);
core::StatValues read(RC::Unreal::UObject* keeper);
// The count in Stats, or null if the keeper doesn't keep that stat.
float* slot(RC::Unreal::UObject* keeper, std::uint8_t stat);
// StatKeeper:AddValue. False if it couldn't be called.
bool add(RC::Unreal::UObject* keeper, std::uint8_t stat, float amount);
// AddValue with the keeper's own count left as it was. What the add feeds (the stat delegate, so
// challenges) still runs, and the achievement check sees the count without it.
bool add_held(RC::Unreal::UObject* keeper, std::uint8_t stat, float amount);

} // namespace gsscoop::game::player_stats
