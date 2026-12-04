#pragma once
#include "core/sync/LockTable.h"
#include "core/session/Session.h"

#include <set>

namespace RC::Unreal
{
class UObject;
class UClass;
} // namespace RC::Unreal

namespace gsscoop::game
{

class EntityRegistry;
class HookRegistry;

// One player per register and per pump (docs/systems/shop.md, fuel.md). Each side watches its own
// stations; using one claims it on the host, and the game's interaction is skipped for everyone else.
class StationLocks
{
  public:
    void install(HookRegistry& hooks);
    void start(core::Role role);
    void stop();

    void tick(core::Session& session, EntityRegistry& entities, double now);
    void on_join(core::Session& session, core::PlayerId id);                                    // host
    void on_left(core::Session& session, core::PlayerId id);                                    // host
    void on_claim(core::Session& session, core::PlayerId from, core::NetId station);            // host
    void on_release(core::Session& session, core::PlayerId from, core::NetId station);          // host
    void on_state(const core::LockStateMsg& state);                                             // client
    core::PlayerId holder(core::NetId station) const { return m_locks.holder(station); }

  private:
    enum class Kind
    {
        None,
        Register,
        Pump,
    };

    Kind kind_of(RC::Unreal::UObject* obj);
    bool in_use(RC::Unreal::UObject* obj, Kind kind);
    bool blocks(RC::Unreal::UObject* station);
    bool claim_local(core::Session& session, core::NetId id);  // false if the host lost the race
    void give_up(core::NetId id);
    void release_local(core::Session& session, core::NetId id);

    core::LockTable m_locks;
    core::Role m_role{core::Role::Host};
    bool m_running{};
    core::PlayerId m_local{core::k_no_player};
    EntityRegistry* m_entities{};
    std::set<core::NetId> m_using;
    std::set<core::NetId> m_block_logged;
    double m_next_poll{};
    RC::Unreal::UClass* m_register_class{};
    RC::Unreal::UClass* m_pump_class{};
};

} // namespace gsscoop::game
