#pragma once
// Client copies of host actors (cars, customers): classes loaded on demand, spawned without an AI
// controller, moved by teleport. Game thread only.
#include "core/Types.h"

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <Unreal/FWeakObjectPtr.hpp>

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
    // or the spawn fails.
    RC::Unreal::UObject* spawn(RC::Unreal::UWorld* world, const std::string& class_path, const core::Pose& pose,
                               const std::function<void(RC::Unreal::UObject*)>& before_begin_play = {});

    // Finds the class, or loads it if no instance has loaded it yet. Cached. A class that fails to load
    // is logged once and not tried again until clear_failed.
    RC::Unreal::UClass* load_class(const std::string& path);

    // Called before a map loads. Shared by every spawner.
    static void clear_failed();

  private:
    std::map<std::string, RC::Unreal::FWeakObjectPtr> m_classes;
};

// Teleports an actor to a pose only when the pose changed, plus a refresh now and then in case the
// game moved it. reset() whenever the actor changes, so a new one always gets placed.
class ActorPlacement
{
  public:
    // False if the pose is the one placed last time.
    bool place(RC::Unreal::UObject* actor, const core::Pose& pose, double now);
    void reset() { m_placed = false; }
    // How far something else moved the actor from where place() last put it, in cm; 0 if never placed.
    float drift(RC::Unreal::UObject* actor) const;
    void put_back(RC::Unreal::UObject* actor) const;

  private:
    core::Pose m_pose;
    double m_refresh_at{};
    bool m_placed{};
};

// An asset by its object path, loaded (blocking) if nothing has loaded it yet. Null if it can't be.
RC::Unreal::UObject* find_or_load_object(const std::string& path);
RC::Unreal::UObject* field_object(RC::Unreal::UObject* obj, const wchar_t* name);
// The fields spawning and placing write; false and one error line if the game's differ.
bool check_spawn_layout(std::string_view system);
void set_component_tick(RC::Unreal::UObject* component, bool enabled);
void place_actor(RC::Unreal::UObject* actor, const core::Pose& pose);
// place_actor for an actor whose root may be Static, as every placed shelf and decoration is.
void place_fixed_actor(RC::Unreal::UObject* actor, const core::Pose& pose);
void destroy_actor(RC::Unreal::FWeakObjectPtr& actor);
std::string short_class_name(const std::string& path);

} // namespace gsscoop::game
