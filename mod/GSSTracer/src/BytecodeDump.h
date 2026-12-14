#pragma once
// Writes one file per loaded /Game/ Blueprint class listing, for each of its functions, the functions it
// calls and the properties it touches. Game thread only; freezes the game for a few seconds.
#include <filesystem>
#include <string_view>

namespace gsstracer
{

// Returns the number of class files written.
int dump_blueprint_bytecode(const std::filesystem::path& out_dir);

// Writes one function's bytecode in hex and, by offset, the functions and properties it refers to.
// function_path is a full path such as /Game/A/B.B_C:DoThing. False when no loaded function has it.
bool dump_function_script(std::string_view function_path, const std::filesystem::path& out_file);

} // namespace gsstracer
