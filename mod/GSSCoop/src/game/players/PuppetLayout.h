#pragma once
// The character fields a puppet's walk reads and writes. Game thread only.
#include "game/engine/Prop.h"

namespace gsscoop::game::puppet
{

// AAICharacterBase
extern const Prop<float> k_walk_speed_multiplier;
extern const Prop<float> k_base_walk_speed;
// The new body animation Blueprints; the older models' one has none.
extern const Prop<float> k_anim_walk_speed_multiplier;
extern const Prop<float> k_max_walk_speed;
extern const LayoutTable k_layout;

} // namespace gsscoop::game::puppet
