#include "ToolMenu.h"

namespace gsscoop::core
{
namespace
{

struct Slot
{
    std::string_view tool;
    std::uint8_t choice;
};

// From the switch in PlayerCharacter_BP_C's "Spawn Tool Old". Slots 4, 10, 13, 14 and 16 open a screen and 0
// is the empty hand.
constexpr Slot k_slots[] = {
    {"Broom_BP_C", 1},           {"BP_VacuumGun_C", 2},         {"BigTrashBag_BP_C", 3},
    {"Picklock_C", 5},           {"DecalSprayingTool_BP_C", 6}, {"JerryCan_BP_C", 7},
    {"Hammer_BP_C", 8},          {"PaintBrush_BP_C", 9},        {"BP_CommunicationDevice_C", 11},
    {"HandHeldCannon_BP_C", 12}, {"BP_Wrench_C", 15},
};

} // namespace

std::optional<std::uint8_t> tool_menu_slot(std::string_view tool_class)
{
    const auto dot = tool_class.rfind('.');
    const std::string_view name = dot == std::string_view::npos ? tool_class : tool_class.substr(dot + 1);
    for (const auto& slot : k_slots)
    {
        if (slot.tool == name)
        {
            return slot.choice;
        }
    }
    return std::nullopt;
}

} // namespace gsscoop::core
