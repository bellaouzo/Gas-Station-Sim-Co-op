#pragma once
// The car wash (docs/systems/maintenance.md, "Implemented: car wash"). The host owns the pump pressure and
// the customer cars in the wash stations. A client's washing uses pressure in its own game and is reported;
// its own pressure counter stays at 0, so its game never drops pump trash of its own. A client that washes
// a host car clean asks the host to finish it. Game thread only.
#include "core/Every.h"
#include "core/session/Actions.h"
#include "core/sync/CarWashSync.h"
#include "game/engine/CachedObject.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <Unreal/FWeakObjectPtr.hpp>
#include <vector>

namespace gsscoop::game
{

class CustomerShare;
class PlayerActions;

class CarWashShare final : public SyncSystem
{
  public:
    CarWashShare(PlayerActions& actions, CustomerShare& customers) : m_actions(actions), m_customers(customers) {}

    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    // Also the rate limit for both messages.
    static constexpr double k_poll_interval = 0.2;
    // A client keeps its own gauge this long after its washing last used the pump.
    static constexpr double k_hold = 1.0;
    static constexpr int k_pistol_logs = 16;

    struct Bay // client: one station as the host last sent it
    {
        core::Vec3 pos;
        core::WashBay host;
        RC::Unreal::FWeakObjectPtr station;
        core::NetId written{core::k_no_entity}; // the car the mod put in this station here
        core::NetId painted_car{core::k_no_entity};
        std::uint8_t painted{}; // percent of the host's progress already painted onto that replica
        int paint_failures{};
    };

    bool on_finish(RC::Unreal::UObject* station);
    std::vector<RC::Unreal::UObject*> stations(double now);
    core::WashBay read_bay(RC::Unreal::UObject* station,
                           const std::vector<std::pair<core::NetId, RC::Unreal::UObject*>>& cars);
    // host
    void host_tick(SyncContext& ctx);
    void on_used(core::PlayerId from, const core::CarWashUsedMsg& msg);
    core::ActionReply on_done(core::PlayerId from, core::NetId vehicle);
    // client
    void client_tick(SyncContext& ctx);
    void client_pressure(SyncContext& ctx, RC::Unreal::UObject* wash);
    void client_bay(SyncContext& ctx, Bay& bay, const std::vector<RC::Unreal::UObject*>& here);
    void client_start(Bay& bay, RC::Unreal::UObject* station, RC::Unreal::UObject* car);
    void client_paint(Bay& bay, RC::Unreal::UObject* replica, bool done);
    void on_car(const core::CarWashCarMsg& msg);
    void ask_done(SyncContext& ctx, core::NetId vehicle, const char* how);

    PlayerActions& m_actions;
    CustomerShare& m_customers;
    core::CarWashSync m_sync;
    CachedObject m_wash;
    std::vector<RC::Unreal::FWeakObjectPtr> m_stations;
    core::Every m_station_search{k_object_search_interval};
    core::Every m_poll{k_poll_interval};
    std::vector<Bay> m_bays;
    std::vector<core::NetId> m_asks; // client: cars to report, from the finish hook
    std::optional<float> m_last_gauge;
    bool m_applying{};
    bool m_painting{};
    int m_pistol_logs{};
    bool m_announced{};
    bool m_fallback_logged{};
    std::size_t m_sent{};
    std::size_t m_used{};
    std::size_t m_applied{};
    std::size_t m_finished{};
};

} // namespace gsscoop::game
