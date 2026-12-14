#pragma once
// Playing one of core::BodyAnimPick's animations on a puppet's body: what ToolBodyAnim and PuppetGestures
// share. Unreal 4.27 plays an animation only on the skeleton it was made for. Game thread only.
#include "core/sync/BodyAnimPick.h"

#include <cstdint>
#include <string>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

// What the body plays on: the anim instance's skeleton, or its mesh's before the instance has one.
std::string body_skeleton(RC::Unreal::UObject* instance, RC::Unreal::UObject* mesh);

// Loads pick's animations in the background, in order, until one is made for its skeleton, then the chosen
// one's montage. False while one is still loading; true once there is an answer (pick.chosen() or none).
bool pick_body_anim(RC::Unreal::UWorld* world, core::BodyAnimPick& pick, double now);

struct SlotPlay
{
    RC::Unreal::UObject* montage{}; // null if it didn't start
    std::string slot;
    std::string why; // why it didn't start
};

// Plays anim in the slot of its montage (SlotAnimTracks[0], else DefaultSlot), loops times.
SlotPlay play_in_slot(RC::Unreal::UObject* instance, const core::BodyAnim& anim, std::int32_t loops, float blend_in,
                      float blend_out);
bool montage_playing(RC::Unreal::UObject* instance, RC::Unreal::UObject* montage);
void stop_montage(RC::Unreal::UObject* instance, RC::Unreal::UObject* montage, float blend_out);

} // namespace gsscoop::game
