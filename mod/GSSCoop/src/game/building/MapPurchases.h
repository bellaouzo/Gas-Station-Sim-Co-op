#pragma once
// Decoration and camper purchases read from this machine's game: the price table (GSSWorldSettings.DT_Cameras),
// what is next to unlock, and the local wallet. Game thread only.
#include "core/sync/Achievements.h"
#include "core/sync/MapPurchase.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UDataTable;
} // namespace RC::Unreal

namespace gsscoop::game
{

class Buildings;

// The game's own check for a gameplay tag (ActionManagerSubsystem:IsGameplayStuffUnlocked) and a DLC. An
// empty or None tag and DLC 0 always pass.
bool gameplay_unlocked(RC::Unreal::UObject* action_manager, RC::Unreal::UObject* game_state, const std::string& tag,
                       std::uint8_t dlc);

// A DT_Cameras row's kind, which decides what the decoration screen announces when it is bought.
struct MapRowKind
{
    std::string sector; // the Sector text as this game shows it
    std::uint8_t camera_type{};
    bool interactable{};
};

class MapPurchases
{
  public:
    explicit MapPurchases(Buildings& buildings) : m_buildings(buildings) {}

    // Ownership, price row, tag and DLC of one map.
    core::MapOffer offer(const std::string& map, double now);
    // The camera's next map to unlock (ADecorationCamera:GetNextDecorationMapToUnlock); map is empty if there
    // is none.
    core::MapOffer decoration(RC::Unreal::UObject* camera, double now);
    // A camper map; next is false if GSSWorldSettings.CampersData doesn't list it.
    core::MapOffer camper(const std::string& map, double now);

    std::optional<MapRowKind> row_kind(const std::string& map, double now);
    // Every DT_Cameras row with what the decoration screen's AchievementCheck reads of it.
    std::vector<core::DecorationRow> decoration_rows(double now);

    std::int32_t shop_level(double now);
    std::optional<float> money();
    // Host: AddMoney on the local player state, as the purchase screens do. Negative money refunds.
    bool pay(float price, bool camper);

    // The camera an open decoration screen shows (PC_DecorationBase_WBP_C.CurrentDecorationCamera).
    static RC::Unreal::UObject* screen_camera(RC::Unreal::UObject* widget);
    // The camper an open camper screen offers (WBP_CampersStatus_C.CurrentMap).
    static std::string screen_camper(RC::Unreal::UObject* widget);
    // Redraws open decoration and camper screens after a map arrives from the host.
    static void refresh_screens();

  private:
    RC::Unreal::UDataTable* cameras_table(double now);
    const std::uint8_t* find_row(const std::string& map, double now);
    bool read_row(core::MapOffer& offer, double now);
    bool unlocked(const std::string& tag, std::uint8_t dlc, double now);

    Buildings& m_buildings;
};

} // namespace gsscoop::game
