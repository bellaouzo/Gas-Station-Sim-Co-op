#pragma once
// Object lookups that stay cheap when nothing matches. UE4SS's StaticFindObject walks every object in
// the game on a miss, which costs milliseconds per call in a loaded map. These use the engine's hash
// tables when UE4SS has them, and fall back to the UE4SS calls when it doesn't. Game thread only.
#include <string_view>
#include <vector>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// A full path, like "/Game/Maps/X.X_C" or "/Script/Engine.Actor:K2_DestroyActor".
RC::Unreal::UObject* find_object(std::wstring_view path);
RC::Unreal::UObject* find_object(std::string_view path);

template <class T> T* find_object_as(std::wstring_view path)
{
    return static_cast<T*>(find_object(path));
}

// An object whose outer is outer itself, by its short name.
RC::Unreal::UObject* find_child(RC::Unreal::UObject* outer, std::wstring_view name);

// UObjectGlobals::FindAllOf and FindFirstOf: instances of the class with this short name and of its
// subclasses, without class default objects. The class itself is looked up once and kept for a while.
// find_first_of also skips destroyed objects.
void find_all_of(std::wstring_view class_name, std::vector<RC::Unreal::UObject*>& out);
RC::Unreal::UObject* find_first_of(std::wstring_view class_name);

// Before a map load: the classes kept above may be about to go.
void clear_lookup_cache();

} // namespace gsscoop::game
