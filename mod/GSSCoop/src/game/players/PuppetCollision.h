#pragma once
// A puppet's capsule blocks pawns, so players can't walk through each other. Nothing else on the puppet collides,
// and the capsule ignores every other channel, so traces, triggers, items and vehicles pass it as before.
// Game thread only.
#include "core/sync/CapsuleOverlap.h"

#include <optional>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class PuppetCollision
{
  public:
    // Once after spawning; the capsule starts off. False, with nothing on the puppet colliding, if it has no
    // capsule or a call fails.
    bool setup(RC::Unreal::UObject* puppet);
    // Blocks unless lag has moved the puppet into the local player (core::puppet_blocks). centre is where the
    // puppet was just placed. player is the local pawn's capsule, whose radius the puppet takes; without it the
    // puppet just blocks. True when blocking changed.
    bool follow(RC::Unreal::UObject* puppet, const core::Vec3& centre, float half_height,
                const std::optional<core::Capsule>& player);
    void off(RC::Unreal::UObject* puppet);
    bool blocking() const { return m_blocking; }

  private:
    bool set_blocking(RC::Unreal::UObject* puppet, bool on);

    bool m_ready{};
    bool m_blocking{};
    bool m_fitted{};
    float m_radius{};
};

// A pawn's capsule where it stands now; nullopt without one.
std::optional<core::Capsule> pawn_capsule(RC::Unreal::UObject* pawn);

} // namespace gsscoop::game
