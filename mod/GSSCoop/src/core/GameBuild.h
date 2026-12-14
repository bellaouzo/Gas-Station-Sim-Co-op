#pragma once
#include <cstdint>
#include <string>

namespace gsscoop::core
{

// The Steam build of the game this GSSCoop was checked on, as in the README's compatibility table.
inline constexpr std::uint32_t k_tested_game_build = 22000268;

// A warning when the running build isn't the tested one. Empty for the tested build and for 0 (Steam never said).
std::string untested_build_note(std::uint32_t build);

} // namespace gsscoop::core
