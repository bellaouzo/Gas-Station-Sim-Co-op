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

class ToolPartPool
{
  public:
    // A kept copy of this part, shown again, or a new one; null if the mesh can't be loaded. fresh is
    // true for a new one, which still needs its animation.
    RC::Unreal::UObject* take(RC::Unreal::UWorld* world, const core::ToolPart& part, bool& fresh);
    // Hides the copy for later, or destroys it when the pool is full. Clears actor either way.
    void give_back(RC::Unreal::FWeakObjectPtr& actor, const core::ToolPart& part);
    void clear();

  private:
    struct Kept
    {
        std::string key;
        RC::Unreal::FWeakObjectPtr actor;
    };

    static constexpr std::size_t k_max_kept = 12;

    std::vector<Kept> m_kept;
};

} // namespace gsscoop::game
