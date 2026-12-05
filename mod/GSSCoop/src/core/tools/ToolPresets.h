#pragma once
// Target values behind the maintenance and customer rows of the Host tools tab.
#include "core/sync/RegisterWearSync.h"
#include "core/tools/ToolLog.h"
#include "core/Types.h"

#include <cstdint>
#include <vector>

namespace gsscoop::core
{

enum class RegisterDirt
{
    Clean,
    Half,
    AlmostBlocked, // just above the level where the register stops scanning
    Blocked,       // below it
};

// block is ACashShop.BlockCashWhenReachThisDurability, 0 or less when unknown (then a tenth of max).
// critical is set below the block level.
RegisterWear register_dirt(RegisterDirt dirt, float max, float block);
const char* register_dirt_text(RegisterDirt dirt);

// How many to spawn for the picked amount, at least 1 and never above most.
int spawn_count(GiveAmount amount, int most);

// count points around center at a distance between inner and outer, spread evenly around the circle
// with some jitter from seed. z is center.z.
std::vector<Vec3> scatter_around(const Vec3& center, int count, float inner, float outer, std::uint32_t seed);

// The litres to add (negative to remove) to bring the tank to fraction of its capacity.
float tank_change(float level, float capacity, float fraction);

} // namespace gsscoop::core
