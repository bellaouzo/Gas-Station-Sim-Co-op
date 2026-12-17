#pragma once
// Player-driven vehicles (Rudy the digger; docs/systems/vehicles.md). The driver's game simulates the vehicle
// and streams its pose, arm, sand, overheat, engine and wheels; the host relays it. Everyone else holds the
// vehicle still and puts it where the stream says, with the driver's character in the seat. One driver at a time comes
// from the seat lock in StationLocks. Game thread only.
#include "core/Every.h"
#include "core/protocol/VehicleMessages.h"
#include "core/sync/DriveOwner.h"
#include "core/sync/Interpolator.h"
#include "core/sync/NozzleTable.h"
#include "core/Version.h"
#include "game/SyncSystem.h"
#include "VehicleEffects.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class EntityRegistry;
class PuppetManager;
class StationLocks;

class VehicleShare final : public SyncSystem
{
  public:
    VehicleShare(const StationLocks& locks, PuppetManager& puppets) : m_lock_table(locks), m_puppets(puppets) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    // Vehicles held still for another player can drive again.
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_left(SyncContext& ctx, core::PlayerId id) override;
    void dump_state(std::vector<std::string>& out, double now) const override;
    // Who drives the vehicle: this player when it is driven here, else the seat's holder or the player whose
    // poses say they sit in it.
    core::PlayerId driver_of(core::NetId id) const;

  private:
    struct Shown
    {
        core::Interpolator motion;
        core::Interpolator arm; // pos.x is the hold, pos.y the target hold
        core::PlayerId driver{core::k_no_player};
        core::VehiclePoseMsg last;
    };

    void on_pose(SyncContext& ctx, core::PlayerId from, const core::VehiclePoseMsg& msg);
    bool reset_pressed();
    void find_vehicles(double now);
    void read_mine(double now);
    void show(core::NetId id, core::PlayerId from, const core::VehiclePoseMsg& msg, double now);
    void stop_showing(core::NetId id, const core::VehiclePoseMsg* last);
    void place_shown(double now);
    void hold(RC::Unreal::UObject* vehicle, core::NetId id);
    void release(core::NetId id);
    void seat_drivers();
    // The vehicle's name for the log.
    static std::string name_of(RC::Unreal::UObject* vehicle);

    const StationLocks& m_lock_table;
    PuppetManager& m_puppets;
    std::set<core::PlayerId> m_seated;
    const StationLocks* m_locks{};
    EntityRegistry* m_entities{};
    core::PlayerId m_local{core::k_no_player};
    std::vector<core::NetId> m_vehicles;
    core::Every m_scan{2.0};
    core::Every m_read{core::k_send_interval};
    std::map<core::NetId, core::DriveOwner> m_mine;
    std::map<core::NetId, int> m_heat_band; // fifths of the overheat limit while this machine drives
    std::vector<std::pair<core::VehiclePoseMsg, bool>> m_outgoing; // reliable when true
    std::uint32_t m_seq{};
    bool m_reset_pending{};
    core::NozzleTable m_drivers;
    core::DriverSeats m_seats;
    std::map<core::NetId, Shown> m_shown;
    std::map<core::NetId, RC::Unreal::FWeakObjectPtr> m_held; // physics off here for another player's pose
    VehicleEffects m_effects;
};

} // namespace gsscoop::game
