#pragma once
// The systems for the station's doors, walls, roof, floor, stickers, queue points and register looks, as
// one member of SyncSystems. Made in this order.
#include "game/PlayerActions.h"
#include "PlayerDecalShare.h"
#include "QueuePointShare.h"
#include "RegisterStyleShare.h"
#include "RoofFloorShare.h"
#include "ToggleShare.h"
#include "WallPaintShare.h"
#include "WallSwapShare.h"

namespace gsscoop::game
{

struct BuildingParts
{
    explicit BuildingParts(PlayerActions& actions)
        : toggles{actions}, player_decals{actions}, wall_parts{actions}, roof_floors{actions}, queue_points{actions},
          register_styles{actions}
    {
    }

    ToggleShare toggles;
    WallPaintShare walls;
    PlayerDecalShare player_decals;
    WallSwapShare wall_parts;
    RoofFloorShare roof_floors;
    QueuePointShare queue_points;
    RegisterStyleShare register_styles;
};

} // namespace gsscoop::game
