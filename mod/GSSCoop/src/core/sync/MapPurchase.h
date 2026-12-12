#pragma once
// Decorations and campers a client buys through the host (docs/systems/building.md, "Implemented").
#include "core/protocol/ActionMessages.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace gsscoop::core
{

// The host checks, pays for and unlocks a decoration sector. Args: the map name (encode_name_arg).
inline constexpr ActionId k_action_buy_decoration = 70;
// The same for a camper (RV camp). Args: the camper's map name.
inline constexpr ActionId k_action_buy_camper = 71;

// What one machine's game says about a map someone wants to buy, read from its own world.
struct MapOffer
{
    std::string map;
    bool owned{};        // already in UnlockedMaps or DecorationsHidden
    bool next{true};     // the camera's next map to unlock, or a listed camper
    bool unlocked{true}; // required tag and DLC
    bool has_row{};      // found in the price table
    float price{};
    std::int32_t min_level{};
    std::int32_t blueprints{}; // building blueprint items the buyer must hand in
};

enum class BuyCheck
{
    Ok,
    Unknown, // no map, or no price for it
    Owned,
    NotNext,
    Locked,
    Level,
    Blueprints, // the items are in the buyer's own inventory, so the host can't take them
    Money,
};

BuyCheck check_buy(const MapOffer& offer, std::int32_t shop_level, float money);
const char* buy_check_text(BuyCheck check);

// What the decoration screen announces after its own buy, worked out from the map's DT_Cameras row.
// EBuildingType for the row's Sector text ("Parking" is PARKING): OnBuildingUpgraded(type, 1, false).
std::optional<std::uint8_t> sector_building(std::string_view sector);
// ECameraType DECORATION (1) and not interactive is the screen's NORMAL_DECORATION, the only kind it
// fires OnDecoractionCameraBought for.
bool announces_decoration(std::uint8_t camera_type, bool interactable);

// Client: maps asked for and not answered yet, so a second click doesn't buy the same thing again.
class PendingBuys
{
  public:
    static constexpr double k_timeout = 15.0;

    // False if this map is already being asked for.
    bool add(const std::string& map, double now);
    bool contains(const std::string& map, double now) const;
    void done(const std::string& map) { m_asked.erase(map); }
    void clear() { m_asked.clear(); }

  private:
    std::map<std::string, double> m_asked;
};

} // namespace gsscoop::core
