#include "Achievements.h"

namespace gsscoop::core
{
namespace
{

constexpr std::uint8_t k_camera_decoration = 1;

struct CamperAchievement
{
    std::string_view map;
    const char* achievement;
};

constexpr CamperAchievement k_campers[] = {
    {"Caravan_01", "GSS_ACH_42_CARAVAN_01"},
    {"Caravan_03", "GSS_ACH_43_CARAVAN_02"},
    {"Caravan_05", "GSS_ACH_44_CARAVAN_03"},
};

} // namespace

bool is_achievement(std::string_view name)
{
    return !name.empty() && name != "None";
}

std::optional<std::string> camper_achievement(std::string_view map)
{
    for (const auto& c : k_campers)
    {
        if (c.map == map)
        {
            return std::string(c.achievement);
        }
    }
    return std::nullopt;
}

std::vector<std::string> decoration_achievements(std::string_view bought, const std::vector<DecorationRow>& rows)
{
    std::vector<std::string> out;
    if (bought == "Decoration_Basketball")
    {
        out.emplace_back("GSS_ACH_92_BASKETBALL");
    }
    int all = 0;
    int owned = 0;
    for (const auto& row : rows)
    {
        if (row.camera_type != k_camera_decoration || row.interactable || !row.dlc_enabled)
        {
            continue;
        }
        ++all;
        if (row.owned || row.map == bought)
        {
            ++owned;
        }
    }
    if (owned == all)
    {
        out.emplace_back("GSS_TW_ACH_LOVER_OF_OCEAN_ART");
    }
    return out;
}

} // namespace gsscoop::core
