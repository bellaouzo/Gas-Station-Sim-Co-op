#pragma once
// Finding the actors EntityRegistry shares. Game thread only.
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

// A live actor that is no class default or archetype.
bool usable_actor(RC::Unreal::UObject* obj);

// FindAllOf for several class names at once, one list per name.
std::vector<std::vector<RC::Unreal::UObject*>> find_all_of_each(const std::vector<std::wstring>& names);

} // namespace gsscoop::game
