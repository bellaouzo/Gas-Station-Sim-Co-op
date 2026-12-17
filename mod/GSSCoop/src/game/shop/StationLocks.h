#pragma once
#include "core/Every.h"
#include "core/protocol/StockMessages.h"
#include "core/sync/LockTable.h"
#include "game/SyncSystem.h"

#include <set>
#include <string>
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

// One player per register, per pump, per car wash pistol and per driver's seat (docs/systems/shop.md, fuel.md,
// maintenance.md, vehicles.md). Each side watches its own stations; using one claims it on the host, and the game's
// interaction is skipped for everyone else.
class StationLocks final : public SyncSystem
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    // the lock callbacks read the registry, and the world may already be gone
    void detach() override { stop(); }
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    void on_left(SyncContext& ctx, core::PlayerId id) override; // host
    core::PlayerId holder(core::NetId station) const { return m_locks.holder(station); }
    void dump_state(std::vector<std::string>& out, double now) const override;

  private:
    void on_claim(SyncContext& ctx, core::PlayerId from, core::NetId station);   // host
    void on_release(SyncContext& ctx, core::PlayerId from, core::NetId station); // host
    void on_state(const core::LockStateMsg& state);                              // client

    enum class Kind
    {
        None,
        Register,
        Pump,
        Wash,
        Vehicle,
    };

    Kind kind_of(RC::Unreal::UObject* obj);
    std::vector<core::NetId> stations(EntityRegistry& entities);
    bool in_use(RC::Unreal::UObject* obj, Kind kind);
    bool blocks(RC::Unreal::UObject* station);
    bool blocks_pistol(RC::Unreal::UObject* pistol);
    // The F press of a player looking at a vehicle someone else drives.
    bool blocks_vehicle(RC::Unreal::UObject* character);
    bool claim_local(SyncContext& ctx, core::NetId id); // false if the host lost the race
    void give_up(core::NetId id);
    void release_local(SyncContext& ctx, core::NetId id);

    core::LockTable m_locks;
    core::PlayerId m_local{core::k_no_player};
    EntityRegistry* m_entities{};
    std::set<core::NetId> m_using;
    std::set<core::NetId> m_block_logged;
    core::Every m_poll{0.2};
    bool m_poll_now{};
    RC::Unreal::UClass* m_register_class{};
    RC::Unreal::UClass* m_pump_class{};
    RC::Unreal::UClass* m_wash_class{};
    RC::Unreal::UClass* m_vehicle_class{};
};

} // namespace gsscoop::game
