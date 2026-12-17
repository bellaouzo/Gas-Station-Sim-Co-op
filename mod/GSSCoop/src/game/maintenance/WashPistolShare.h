#pragma once
// Car wash pistols in other players' hands (docs/systems/maintenance.md). Only the look and sound: the game
// here still has the pistol on its station with no holder. The holder streams the pistol's pose, spray and
// nozzle; the host relays them. Game thread only.
#include "core/Every.h"
#include "core/protocol/CarWashMessages.h"
#include "core/sync/Interpolator.h"
#include "core/sync/NozzleTable.h"
#include "core/sync/WashPistolSync.h"
#include "core/Version.h"
#include "game/SyncSystem.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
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

class WashPistolShare final : public SyncSystem
{
  public:
    explicit WashPistolShare(const StationLocks& locks) : m_lock_table(locks) {}

    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    // Puts every pistol shown for another player back on its station.
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_left(SyncContext& ctx, core::PlayerId id) override;
    std::string dump() const override;

  private:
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

    struct Settling
    {
        RC::Unreal::FWeakObjectPtr cable;
        double until{};
    };

    struct Outgoing
    {
        core::WashPistolMsg msg;
        bool reliable{};
    };

    void on_msg(SyncContext& ctx, core::PlayerId from, const core::WashPistolMsg& msg);
    void find_stations(double now);
    void read_mine(RC::Unreal::UObject* pawn, double now);
    void show(core::NetId station, core::PlayerId from, const core::WashPistolMsg& msg,
              const core::PistolChange& change, double now);
    void show_look(core::NetId station, core::PlayerId from, RC::Unreal::UObject* pistol,
                   const core::WashPistolMsg& msg, const core::PistolChange& change);
    void set_up(Shown& shown, RC::Unreal::UObject* station, RC::Unreal::UObject* pistol);
    void put_back(core::NetId station, double now);
    void place_shown(double now);
    void settle(double now);

    EntityRegistry* m_entities{};
    const StationLocks& m_lock_table;
    const StationLocks* m_locks{};
    RC::Unreal::UClass* m_station_class{};
    bool m_looked_up{};
    std::vector<core::NetId> m_stations;
    // Each station's pistol, in step with m_stations and looked up again with it, so the read that runs
    // while nobody holds one is a single field per station.
    std::vector<RC::Unreal::FWeakObjectPtr> m_pistols;
    core::Every m_scan{2.0};
    core::Every m_read{core::k_send_interval};
    core::PistolStream m_mine;
    std::vector<Outgoing> m_outgoing;
    std::uint32_t m_seq{};
    core::NozzleTable m_table;
    core::PistolLooks m_looks;
    std::map<core::NetId, Shown> m_shown;
    std::vector<Settling> m_settling;
    std::set<core::NetId> m_hose_checked;
    std::set<core::NetId> m_failed; // stations whose spray or nozzle couldn't be shown, logged once
    std::size_t m_sent{};
    std::size_t m_shown_count{};
};

} // namespace gsscoop::game
