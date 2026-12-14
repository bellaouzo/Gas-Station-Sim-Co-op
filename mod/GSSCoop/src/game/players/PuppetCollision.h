#pragma once
// A puppet's body blocks pawns, so players can't walk through each other. The blocking shape is the character
// mesh's physics asset (torso, limbs, head) when it has one, else a capsule as wide as the body. Nothing else on
// the puppet collides, and the body ignores every other channel, so traces, triggers, items and vehicles pass it
// as before. Game thread only.
#include "core/sync/CapsuleOverlap.h"

#include <optional>
#include <string_view>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class PuppetCollision
{
  public:
    // The fields the body writes; false and one error line if the game's differ.
    static bool check_layout(std::string_view system);
    // Once after spawning; the body starts off. False, with nothing on the puppet colliding, if it has neither a
    // mesh with a physics asset nor a capsule, or a call fails.
    bool setup(RC::Unreal::UObject* puppet);
    // Blocks unless lag has moved the puppet into the local player (core::puppet_blocks). centre is where the
    // puppet was just placed and player the local pawn's capsule; without it the puppet just blocks. True when
    // blocking changed.
    bool follow(RC::Unreal::UObject* puppet, const core::Vec3& centre, float half_height,
                const std::optional<core::Capsule>& player);
    void off(RC::Unreal::UObject* puppet);
    bool blocking() const { return m_blocking; }
    bool on_mesh() const { return m_on_mesh; }

  private:
    bool set_blocking(RC::Unreal::UObject* puppet, bool on);

    bool m_ready{};
    bool m_blocking{};
    bool m_on_mesh{};
};

// A pawn's capsule where it stands now; nullopt without one.
std::optional<core::Capsule> pawn_capsule(RC::Unreal::UObject* pawn);

} // namespace gsscoop::game
