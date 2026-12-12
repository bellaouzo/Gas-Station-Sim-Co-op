#pragma once
// The game's "new item" popup (WBP_NewItem), shown the way PC_Tool_WBP_C:OnItemUnlocked shows it after a
// purchase in the PC Tools tab. Game thread only.
#include "game/engine/CachedObject.h"
#include "game/engine/ReplicaSpawn.h"

#include <string>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class NewItemPopup
{
  public:
    // The item's name as the popup showed it; empty if it couldn't be shown.
    std::string show(const std::string& item, RC::Unreal::UObject* controller, double now);
    void clear() { m_singletons.clear(); }

  private:
    struct Look
    {
        const void* name{}; // FText
        RC::Unreal::UObject* icon{};
    };
    Look look_up(const std::string& item, double now);

    ReplicaSpawner m_classes;
    SingletonCache m_singletons;
};

} // namespace gsscoop::game
