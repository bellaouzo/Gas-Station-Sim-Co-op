#pragma once
// Owned decorations shown or hidden in this machine's game: AGSSGameState.DecorationsHidden and the calls the
// decoration management list makes (DecorationManagementEntry_WBP_C). Game thread only.
#include <cstdint>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class Decorations
{
  public:
    static std::vector<std::string> hidden(RC::Unreal::UObject* game_state);

    // DecorationCamera:UnloadDecorationLevel, the list's hide: unloads the level and its depending maps and
    // moves the name from UnlockedMaps to DecorationsHidden.
    bool hide(RC::Unreal::UObject* camera, const std::string& map);
    // The list's show: LoadDecorationLevel (back into UnlockedMaps, out of DecorationsHidden), then
    // ShowAllActorsOnSameSpotLandmarks(false) and UnloadCollidingLevels.
    bool show(RC::Unreal::UObject* camera, const std::string& map);

    // Redraws an open management list and decoration screens.
    static void refresh_screens();

  private:
    std::int32_t m_next_uuid{0x6D00};
};

} // namespace gsscoop::game
