#pragma once
// A register's counter model and colour, as the hammer's cash desk menu confirms them. The menu's previews
// only change the shown mesh and its material; ApplyNewCashMesh writes the fields the save keeps.
// Game thread only.
#include "core/protocol/HammerMessages.h"

#include <optional>
#include <string>
#include <string_view>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// False, after one error line, if the registers aren't laid out as expected.
bool check_style_layout(std::string_view system);

// CurrentCashMeshIndex and CurrentCashColor, except that the mesh is the one shown when it is a known
// counter. Confirming only a colour applies the menu's MeshIndex, which is 0 until a counter is clicked,
// so the field can say SM_Counter under a counter the player still sees.
std::optional<core::RegisterStyle> read_style(RC::Unreal::UObject* cash_desk);

// Makes CurrentCashMeshIndex match the shown counter, so the save keeps what the player sees.
void keep_shown_mesh(RC::Unreal::UObject* cash_desk, const core::RegisterStyle& style);

// What a save load does: sets both fields, then CashShop_BP:LoadCashAndColor shows them.
bool write_style(RC::Unreal::UObject* cash_desk, const core::RegisterStyle& style, std::string& why);

} // namespace gsscoop::game
