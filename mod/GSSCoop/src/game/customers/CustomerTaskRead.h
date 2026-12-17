#pragma once
// Host: reads what a customer pawn is doing (AAICharacterBase.CurrentActiveTask and TargetActor).
// Game thread only.
#include "core/protocol/CustomerMessages.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UClass;
} // namespace RC::Unreal

namespace gsscoop::game
{

class EntityRegistry;
class HookRegistry;

// Host: whether a customer reached its register, where the game adds it to the HUD line. A register task
// is marked when its StartTask runs; a pump task says so itself (TriggeredNotification).
class TaskArrivals
{
  public:
    // active: whether this machine hosts a session now
    void install(HookRegistry& hooks, const char* system, std::function<bool()> active);
    bool started(RC::Unreal::UObject* task) const;
    void clear() { m_started.clear(); }

  private:
    std::vector<RC::Unreal::FWeakObjectPtr> m_started;
};

// Host: reads what each customer is doing. It runs for every customer many times a second, so a task
// class's name and kind are worked out once per class, and a customer whose fields are what they were at
// its last read is done after reading them.
class TaskReader
{
  public:
    // The customer's task if anything in it changed since its last read. The task is "None" between
    // tasks. The target is k_no_entity unless it is a shared station.
    std::optional<core::CustomerTaskMsg> changed(RC::Unreal::UObject* pawn, core::NetId id,
                                                 const EntityRegistry& entities, const TaskArrivals& arrivals);
    void forget(core::NetId id) { m_seen.erase(id); }
    void clear();

  private:
    struct TaskClass
    {
        RC::Unreal::FWeakObjectPtr cls;
        std::string name;
        bool fuel{}; // a TakeFuel_C
    };
    struct Seen
    {
        RC::Unreal::UObject* task{};
        RC::Unreal::UClass* cls{};
        RC::Unreal::UObject* assistant{};
        core::NetId target{core::k_no_entity};
        float fuel{};
        std::uint8_t result{};
        bool arrived{};

        bool operator==(const Seen&) const = default;
    };

    const TaskClass& task_class(RC::Unreal::UObject* task);

    std::unordered_map<RC::Unreal::UClass*, TaskClass> m_classes;
    std::unordered_map<core::NetId, Seen> m_seen;
};

// The target actor's object name, for the log when it isn't an entity.
std::string target_name(RC::Unreal::UObject* pawn);

} // namespace gsscoop::game
