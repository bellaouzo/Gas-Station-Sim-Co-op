#pragma once
// One-off achievements for purchases the host makes on a client's behalf. The buyer's own machine grants
// them, as the game's purchase screens would have (docs/systems/quests.md, "Implemented: achievements for
// purchases").
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace gsscoop::core
{

inline constexpr const char* k_trash_order_achievement = "GSS_ACH_17_ORDER_TRASH_COLLECTION";

// False for an empty or None name, which a tech tree node without an achievement holds.
bool is_achievement(std::string_view name);

// WBP_CampersStatus_C:HandleAchievement.
std::optional<std::string> camper_achievement(std::string_view map);

// A DT_Cameras row as PC_DecorationBase_WBP_C:AchievementCheck reads it.
struct DecorationRow
{
    std::string map;
    std::uint8_t camera_type{}; // ECameraType
    bool interactable{};
    bool dlc_enabled{};
    bool owned{}; // in UnlockedMaps or DecorationsHidden
};

// PC_DecorationBase_WBP_C:AchievementCheck(bought): the basketball court's own achievement, then the one
// for owning every plain decoration. bought counts as owned, since the host's MapUnlocked may not be here
// yet. The game calls the second one even when no row counts.
std::vector<std::string> decoration_achievements(std::string_view bought, const std::vector<DecorationRow>& rows);

// Names already granted this session, so each is granted once.
class AchievementLedger
{
  public:
    // True the first time a name is seen.
    bool first(const std::string& name) { return m_granted.insert(name).second; }
    bool granted(const std::string& name) const { return m_granted.contains(name); }
    void clear() { m_granted.clear(); }

  private:
    std::set<std::string> m_granted;
};

} // namespace gsscoop::core
