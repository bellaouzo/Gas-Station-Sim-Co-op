#pragma once
// Logs a Blueprint function's bytecode and every property and function it refers to, to see what a
// check in it reads. A research aid; game thread only.
#include <initializer_list>
#include <string_view>

namespace RC::Unreal
{
class UFunction;
class UStruct;
} // namespace RC::Unreal

namespace gsscoop::game
{

// Names are looked up in the function's own locals and in the classes in `scopes` and their parents.
void log_script(std::string_view system, RC::Unreal::UFunction* function,
                std::initializer_list<RC::Unreal::UStruct*> scopes);

} // namespace gsscoop::game
