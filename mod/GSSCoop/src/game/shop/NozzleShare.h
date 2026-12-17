#pragma once
// Pump nozzles in other players' hands (docs/systems/fuel.md). Only the look: the game here still has
// the nozzle on its pump with no user. The holder streams the nozzle's pose; the host relays it.
// Game thread only.
#include "core/Every.h"
#include "core/protocol/StockMessages.h"
#include "core/sync/Interpolator.h"
#include "core/sync/ItemMotion.h"
#include "core/sync/NozzleTable.h"
#include "game/SyncSystem.h"

#include <cstdint>
#include <map>
#include <set>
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
class StationLocks;

class NozzleShare final : public SyncSystem
{
  public:
    explicit NozzleShare(const StationLocks& locks) : m_lock_table(locks) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    // Puts every nozzle shown for another player back on its pump.
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_left(SyncContext& ctx, core::PlayerId id) override;

  private:
    void on_pose(SyncContext& ctx, core::PlayerId from, const core::NozzlePoseMsg& msg);

    // Another player's nozzle as this machine shows it, and where it hung before.
    struct Shown
    {
        RC::Unreal::FWeakObjectPtr pistol;
        RC::Unreal::FWeakObjectPtr cable;
        core::PlayerId holder{core::k_no_player};
        core::Interpolator motion;
        core::Pose home;
        bool collision{true};
        bool cable_ticked{};
    };

    // A hose kept simulating after its nozzle went back, then left as it was before.
    struct Settling
    {
        RC::Unreal::FWeakObjectPtr cable;
        RC::Unreal::FWeakObjectPtr pistol;
        double until{};
        bool ticked{};
    };

    void find_pumps(double now);
    void read_mine(RC::Unreal::UObject* pawn, double now, bool all);
    void show(core::NetId station, core::PlayerId from, const core::NozzlePoseMsg& msg, double now);
    void set_up(Shown& shown, RC::Unreal::UObject* pump, RC::Unreal::UObject* pistol);
    void put_back(core::NetId station, double now);
    void place_shown(double now, bool check_tick);
    void settle(double now, bool check_tick);

    EntityRegistry* m_entities{};
    const StationLocks& m_lock_table;
    const StationLocks* m_locks{};
    RC::Unreal::UClass* m_pump_class{};
    bool m_looked_up{};
    std::vector<core::NetId> m_pumps;
    core::Every m_scan{2.0};
    core::Every m_read{core::k_send_interval};
    core::Every m_look{0.25};       // every pump, for a nozzle this player took
    core::Every m_tick_check{0.25}; // the hoses of shown and settling nozzles
    bool m_look_now{};
    std::map<core::NetId, core::PoseGate> m_mine;
    std::vector<core::NozzlePoseMsg> m_outgoing;
    std::uint32_t m_seq{};
    core::NozzleTable m_table;
    std::map<core::NetId, Shown> m_shown;
    std::vector<Settling> m_settling;
    std::set<core::NetId> m_hose_checked;
};

} // namespace gsscoop::game
