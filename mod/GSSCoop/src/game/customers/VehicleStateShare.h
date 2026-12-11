#pragma once
// The host's cars parked, lamps, alarm and hood on the clients' replicas (docs/systems/vehicles.md). A
// replica is never driven, so the game never parks it: without this its doors and fuel cap stay unusable.
// A client's click on a replica's hood is made on the host's car instead. Delivery trucks and the tanker
// are left to their own syncs. Game thread only.
#include "core/Every.h"
#include "core/session/Actions.h"
#include "core/sync/VehicleStates.h"
#include "game/SyncSystem.h"

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class CustomerShare;
class HookCall;
class PlayerActions;

class VehicleStateShare final : public SyncSystem
{
  public:
    VehicleStateShare(PlayerActions& actions, CustomerShare& customers) : m_actions(actions), m_customers(customers) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    // what the last hooked call set on a car
    struct Seen
    {
        RC::Unreal::FWeakObjectPtr car;
        bool on{};
    };
    // the replica a car's flags went to, and a key that changes when it is replaced
    struct Shown
    {
        RC::Unreal::FWeakObjectPtr actor;
        core::EntityHandle key{};
    };

    bool recording() const;
    void record(std::map<core::EntityHandle, Seen>& seen, RC::Unreal::UObject* car, bool on);
    // host
    void poll(SyncContext& ctx);
    std::uint8_t read(RC::Unreal::UObject* car) const;
    RC::Unreal::UObject* host_car(core::NetId id) const;
    core::ActionReply on_hood_request(core::PlayerId from, core::NetId vehicle, std::span<const std::uint8_t> args);
    // client
    void apply(double now);
    void apply_one(core::NetId id, RC::Unreal::UObject* car, const core::VehicleChange& change);
    core::EntityHandle key_of(core::NetId id, RC::Unreal::UObject* actor);
    bool on_hood_click(HookCall& call); // true skips the game's own toggle
    void send_hood_asks(SyncContext& ctx);
    core::NetId replica_with_hood(RC::Unreal::UObject* hood) const;

    PlayerActions& m_actions;
    CustomerShare& m_customers;
    std::map<core::EntityHandle, Seen> m_parked; // host: VehicleInteractMode per car
    std::map<core::EntityHandle, Seen> m_alarms; // host: VehicleAlarm per car
    core::VehicleStateHost m_host;
    core::VehicleStateClient m_client;
    core::HoodAsks m_hood_asks;                    // client
    std::map<core::NetId, Shown> m_shown;          // client
    std::map<core::NetId, double> m_unknown_since; // client: flags for a car CustomerShare doesn't know
    core::EntityHandle m_next_key{1};
    bool m_show{};
    bool m_dirty{};
    core::Every m_poll{0.5};
};

} // namespace gsscoop::game
