#pragma once
// Client copies of host actors (cars, customers): classes loaded on demand, spawned without an AI
// controller, moved by teleport. Game thread only.
#include "core/Types.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <functional>
#include <map>
#include <set>
#include <string>

namespace RC::Unreal
{
class UObject;
class UClass;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class ReplicaSpawner
{
  public:
    // Spawns class_path at pose with AutoPossessAI disabled, so BeginPlay never adds an AI controller.
    // before_begin_play may set more of the actor's fields first. Null if the class can't be loaded
    // (logged once per class) or the spawn fails.
    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, const std::string& class_path, const core::Pose& pose,
                               const std::function<void(RC::Unreal::UObject*)>& before_begin_play = {});

    // Finds the class, or loads it if no instance has loaded it yet. Cached.
    RC::Unreal::UClass* load_class(const std::string& path);

  private:

    std::map<std::string, RC::Unreal::FWeakObjectPtr> m_classes;
    std::set<std::string> m_failed;
};

RC::Unreal::UObject* field_object(RC::Unreal::UObject* obj, const wchar_t* name);
void set_component_tick(RC::Unreal::UObject* component, bool enabled);
void place_actor(RC::Unreal::UObject* actor, const core::Pose& pose);
void destroy_actor(RC::Unreal::FWeakObjectPtr& actor);
std::string short_class_name(const std::string& path);

} // namespace gsscoop::game
