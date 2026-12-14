#pragma once
// Colours the top of a player's character in that player's colour (docs/systems/players.md). The colour goes
// on dynamic material instances of the puppet's own body meshes, so customers with the same model keep theirs.
// Game thread only.
#include <cstddef>
#include <cstdint>
#include <string>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// look: the character's class path. rgb: 0xRRGGBB, sRGB. Returns how many material slots took the colour;
// 0 for a look whose top isn't known, or meshes that aren't there.
std::size_t tint_puppet(RC::Unreal::UObject* character, const std::string& look, std::uint32_t rgb);

} // namespace gsscoop::game
