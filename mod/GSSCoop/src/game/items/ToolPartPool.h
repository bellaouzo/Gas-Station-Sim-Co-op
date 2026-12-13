#pragma once
// Tool copies put away, kept hidden for the next time a player holds a tool with the same mesh. Spawning
// a copy and giving it an anim Blueprint takes milliseconds, and players swap tools often. Game thread only.
#include "core/protocol/ItemMessages.h"

#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

// One mesh copy and the animation it was last given ("" for none).
struct ToolCopyPart
{
    RC::Unreal::FWeakObjectPtr actor;
    std::string anim;
};

class ToolPartPool
{
  public:
    // A kept copy of the part's mesh, shown again, or a new one; no actor if the mesh can't be loaded.
    // A kept copy that already plays the part's animation is taken first. fresh is true for a new one.
    ToolCopyPart take(RC::Unreal::UWorld* world, const core::ToolPart& part, bool& fresh);
    // Hides the copy for later, destroying the oldest kept one when the pool is full. Clears copy.
    void give_back(ToolCopyPart& copy, const core::ToolPart& part);
    void clear();

  private:
    struct Kept
    {
        std::string key;
        ToolCopyPart copy;
    };

    // Hidden copies don't tick, so keeping one for each tool a few players swap between costs little.
    static constexpr std::size_t k_max_kept = 24;

    std::vector<Kept> m_kept;
};

} // namespace gsscoop::game
