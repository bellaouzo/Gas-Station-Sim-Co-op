#pragma once
// Riding along in a player vehicle someone else drives (docs/systems/vehicles.md, "Riding along"). The interact
// key on a vehicle another player drives asks the host for a spot on it, and the same key gets off again. The
// host's table says who rides where; every machine carries those players on its copy of the vehicle: the local
// player's own character, and puppets for the others. Game thread only.
#include "core/session/Actions.h"
#include "core/sync/RideSeats.h"
#include "game/players/Riding.h"
#include "game/SyncSystem.h"

#include <cstdint>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class EntityRegistry;
class HookCall;
class Notices;
class PlayerActions;
class PuppetManager;
class VehicleShare;

class RideShare final : public SyncSystem
{
  public:
    RideShare(PlayerActions& actions, const VehicleShare& vehicles, PuppetManager& puppets, Notices& notices)
        : m_actions(actions), m_vehicles(vehicles), m_puppets(puppets), m_notices(notices)
    {
    }

    // Must be installed before StationLocks, whose block on the same key press would otherwise come first.
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    // The local player gets off and every puppet walks again.
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override;
    void on_left(SyncContext& ctx, core::PlayerId id) override;
    void dump_state(std::vector<std::string>& out, double now) const override;

  private:
    bool on_interact(HookCall& call);
    core::ActionReply on_ask(core::PlayerId from, core::NetId vehicle, std::span<const std::uint8_t> args); // host
    void send_ask(SyncContext& ctx);
    void asked(core::NetId vehicle, bool on, core::ActionStatus status, const core::Bytes& data);
    void settle(); // host
    void carry_local(RC::Unreal::UObject* pawn);
    void carry_puppets();
    void step_off(const char* why);
    void put_down(bool step_aside);
    RC::Unreal::UObject* vehicle_actor(core::NetId id) const;
    RC::Unreal::UObject* target_vehicle(RC::Unreal::UObject* character) const;

    PlayerActions& m_actions;
    const VehicleShare& m_vehicles;
    PuppetManager& m_puppets;
    Notices& m_notices;
    EntityRegistry* m_entities{};
    core::PlayerId m_local{core::k_no_player};
    core::RideTable m_table;
    core::RideWish m_wish;
    bool m_dirty{}; // host: the table changed since it went out
    Riding m_mine;  // the local character while it rides
    core::RideSeat m_mine_seat;
    std::set<core::PlayerId> m_carried; // puppets put on a vehicle
};

} // namespace gsscoop::game
