#include "PuppetLayout.h"

namespace gsscoop::game::puppet
{

// AAICharacterBase
const Prop<float> k_walk_speed_multiplier{L"AnimationWalkSpeedMultiplier"};
const Prop<float> k_base_walk_speed{L"BaseWalkAnimationMovementSpeed"};
// The new body animation Blueprints; the older models' one has none.
const Prop<float> k_anim_walk_speed_multiplier{L"Animation Walk Speed Multiplier", Miss::Quiet};
const Prop<float> k_max_walk_speed{L"MaxWalkSpeed"};
const LayoutTable k_layout{
    "player puppets",
    {{L"/Script/GSS2.AICharacterBase", {&k_walk_speed_multiplier, &k_base_walk_speed}},
     {L"/Script/Engine.CharacterMovementComponent", {&k_max_walk_speed}},
     {L"/Game/Assets/Characters/NewBaseMesh/NPC_NBM_Male_AnimBp.NPC_NBM_Male_AnimBp_C",
      {&k_anim_walk_speed_multiplier}},
     {L"/Game/Assets/Characters/NewBaseMesh/Female/NPC_NBM_Female_AnimBp.NPC_NBM_Female_AnimBp_C",
      {&k_anim_walk_speed_multiplier}}}};

} // namespace gsscoop::game::puppet
