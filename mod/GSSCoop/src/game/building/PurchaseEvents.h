#pragma once
// Host: what the decoration screen's own buy tells the game after unlocking a map, done for a map a client
// bought (docs/systems/building.md, "Purchase events"). Quests wait for these. Game thread only.
#include "core/Types.h"

#include <string>

namespace gsscoop::game
{

struct MapRowKind;

// OnDecoractionCameraBought for a plain decoration and OnBuildingUpgraded(type, 1) for the bus stop,
// trailers, toilet and parking sectors. kind is the map's DT_Cameras row; nothing without one.
void announce_map_bought(const std::string& map, const MapRowKind* kind);

// StatKeeper:AddValue(EXTERIOR_DECORATIONS_BOUGHT, 1) on the host's character, credited to player while
// stats are shared, as if player's own screen had bought it.
void credit_decoration_bought(core::PlayerId player);

} // namespace gsscoop::game
