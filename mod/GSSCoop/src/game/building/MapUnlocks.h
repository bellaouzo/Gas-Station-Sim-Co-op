#pragma once
// Bought sectors, decorations and campers: AGSSGameState.UnlockedMaps and the decoration cameras that
// stream them in. Game thread only.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class MapUnlocks
{
  public:
    // The fields the unlocks write; false and one error line if the game's differ.
    static bool check_layout(std::string_view system);

    static std::vector<std::string> unlocked(RC::Unreal::UObject* game_state);
    // unlocked() without the roof sublevel: the hammer swaps it there, and RoofFloorShare follows it.
    static std::vector<std::string> bought(RC::Unreal::UObject* game_state);
    // Adds the name to UnlockedMaps; false if the property won't take it.
    static bool add(RC::Unreal::UObject* game_state, const std::string& map);
    // Takes every entry of the name out of UnlockedMaps; false if the property won't take the change.
    static bool remove(RC::Unreal::UObject* game_state, const std::string& map);

    // The decoration camera whose DecorationMaps has this map, or null.
    static RC::Unreal::UObject* camera_for(const std::string& map);
    // The game's own load of a bought decoration level on its camera (streams it and its depending maps).
    bool load(RC::Unreal::UObject* camera, const std::string& map);
    static bool unload_colliding(RC::Unreal::UObject* camera);
    // What the buying machine's game tells listeners after a purchase: the toilet door's
    // OnMapUnlocked handler, and on the host the traffic the decorations draw.
    static void notify(const std::string& map);
    static void update_traffic(RC::Unreal::UObject* traffic_manager);

    // The maps the building upgrade cameras (UpgradeDecorationCamera_BP_C) stream in and out.
    static std::vector<std::string> upgrade_camera_maps();

  private:
    std::int32_t m_next_uuid{0x6C00};
};

} // namespace gsscoop::game
