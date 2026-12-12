#pragma once
// Fuel in player vehicles (Rudy; docs/systems/vehicles.md, "Implemented: Rudy's fuel"). The host owns each
// tank. Clients send what their game changed (driving, a jerry can poured in) as deltas, the host applies them
// with AddFuel, so its own fuel events and quest objectives see them, and broadcasts the level, which every
// client copies. Game thread only.
#include "core/Every.h"
#include "core/protocol/VehicleMessages.h"
#include "core/sync/VehicleFuelSync.h"
#include "game/SyncSystem.h"

#include <map>
#include <set>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class VehicleFuelShare final : public SyncSystem
{
  public:
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    static constexpr double k_poll_interval = 0.25;

    RC::Unreal::UObject* vehicle(SyncContext& ctx, core::NetId id);
    void poll(SyncContext& ctx, core::NetId id, RC::Unreal::UObject* actor);
    void on_delta(SyncContext& ctx, core::PlayerId from, const core::VehicleFuelDeltaMsg& d); // host
    void on_level(SyncContext& ctx, const core::VehicleFuelMsg& level);                       // client
    void apply(core::NetId id, RC::Unreal::UObject* actor, const core::VehicleFuelMsg& level);

    core::VehicleFuelSync m_sync;
    std::map<core::NetId, RC::Unreal::FWeakObjectPtr> m_actors; // the actor each baseline was read from
    std::set<core::NetId> m_following;                          // client: the host's level is applied
    std::set<core::NetId> m_logged;
    core::Every m_poll{k_poll_interval};
    std::size_t m_applied{};
    bool m_read_warned{};
};

} // namespace gsscoop::game
