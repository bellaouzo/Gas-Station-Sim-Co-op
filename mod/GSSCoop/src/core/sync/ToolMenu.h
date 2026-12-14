#pragma once
// The tool menu's slots (ECircularMenuChoice) and the key item each one spawns in the hand.
// PlayerCharacter_BP_C:SpawnTool switches on the slot and spawns a fixed class (docs/systems/interaction.md,
// "Tools").
#include <cstdint>
#include <optional>
#include <string_view>

namespace gsscoop::core
{

// The slot whose SpawnTool puts this key item in the hand; a class path or its short name. Nullopt for a
// class no slot spawns.
std::optional<std::uint8_t> tool_menu_slot(std::string_view tool_class);

} // namespace gsscoop::core
