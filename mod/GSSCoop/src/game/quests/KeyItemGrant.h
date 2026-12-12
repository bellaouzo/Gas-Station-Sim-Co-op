#pragma once
// A key item for the local player's own ItemInventory, added the way a level pickup and the PC Tools tab
// both add one. Game thread only.
#include "game/players/LocalPlayer.h"

#include <optional>
#include <string>

namespace gsscoop::game
{

enum class KeyGrant
{
    Wait, // no player yet, or the save is still loading and its inventory would replace the item
    Had,
    Given,
    Failed,
};

class KeyItemGrant
{
  public:
    // nullopt while there is no player
    std::optional<bool> has(const std::string& item, double now);
    KeyGrant give(const std::string& item, double now);
    LocalPlayer& local() { return m_local; }

  private:
    LocalPlayer m_local;
};

} // namespace gsscoop::game
