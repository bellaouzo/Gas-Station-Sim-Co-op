#pragma once
// Writes one file per loaded /Game/ Blueprint class listing, for each of its functions, the functions it
// calls and the properties it touches. Game thread only; freezes the game for a few seconds.
#include <filesystem>

namespace gsstracer
{

// Returns the number of class files written.
int dump_blueprint_bytecode(const std::filesystem::path& out_dir);

} // namespace gsstracer
