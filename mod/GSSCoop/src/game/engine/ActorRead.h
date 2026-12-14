#pragma once
// Small reads on actors that several systems share. Game thread only.
#include "core/sync/EntityTable.h"
#include "core/Types.h"

#include <optional>
#include <string>
#include <string_view>

namespace RC::Unreal
{
class UObject;
} // namespace RC::Unreal

namespace gsscoop::game
{

// the address as an opaque key; 0 for null
core::EntityHandle handle_of(RC::Unreal::UObject* obj);
// the full path of the object's class, e.g. "/Game/Blueprints/AI/Humans/AI_Human.AI_Human_C"
std::string class_path(RC::Unreal::UObject* obj);
// A placed or spawned actor that hasn't been destroyed (no class defaults). FindAllOf still returns a
// destroyed actor until garbage collection; this rejects it, as FWeakObjectPtr::Get() does.
bool live_actor(RC::Unreal::UObject* obj);
// destroyed but not yet collected
bool pending_kill(RC::Unreal::UObject* obj);
// the object's class or one of its parents has this short name ("Employee_Base_C")
bool is_a(RC::Unreal::UObject* obj, std::wstring_view class_name);
// an actor-valued property, if it holds a live actor
RC::Unreal::UObject* actor_field(RC::Unreal::UObject* obj, const wchar_t* name);
bool actor_hidden(RC::Unreal::UObject* actor);
// a bool property, bitfield or not; none if the object has no such property
std::optional<bool> read_bool_property(RC::Unreal::UObject* obj, const wchar_t* name);
bool write_bool_property(RC::Unreal::UObject* obj, const wchar_t* name, bool value);
core::Vec3 actor_location(RC::Unreal::UObject* actor);
void read_pose(RC::Unreal::UObject* actor, core::Vec3& pos, core::Rot3& rot);

} // namespace gsscoop::game
