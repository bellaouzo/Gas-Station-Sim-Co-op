#pragma once
// Host: announces every customer it spawns and every customer or car that goes away. Client: keeps
// the host's roster for the replicas (docs/systems/customers.md). Game thread only.
#include "core/CustomerRoster.h"
#include "core/Session.h"

#include <Unreal/FWeakObjectPtr.hpp>

#include <unordered_map>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class EntityRegistry;
class HookRegistry;

class CustomerShare
{
  public:
    void install(HookRegistry& hooks);
    void start(core::Role role, EntityRegistry& entities);
    void stop();

    void tick(core::Session& session, double now);
    void on_join(core::Session& session, core::PlayerId id);  // host
    void on_spawn(const core::CustomerSpawnMsg& spawn);       // client
    void on_gone(core::NetId id);                             // client

    const core::CustomerRoster& roster() const { return m_roster; }

  private:
    void track(RC::Unreal::UObject* controller);
    void scan_existing();
    void drop_dead(core::Session& session);

    core::CustomerRoster m_roster;
    std::unordered_map<core::EntityHandle, RC::Unreal::FWeakObjectPtr> m_actors;  // host only
    std::vector<core::Message> m_outgoing;
    EntityRegistry* m_entities{};
    core::Role m_role{core::Role::Host};
    bool m_running{};
    bool m_scanned{};
    double m_next_check{};
};

} // namespace gsscoop::game
