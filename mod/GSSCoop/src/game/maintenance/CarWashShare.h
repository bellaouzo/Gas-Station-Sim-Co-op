#pragma once
// The car wash (docs/systems/maintenance.md, "Implemented: car wash"). The host owns the pump pressure and
// the customer cars in the wash stations. A client's washing uses pressure in its own game and is reported;
// its own pressure counter stays at 0, so its game never drops pump trash of its own. A client that washes
// a host car clean asks the host to finish it. Game thread only.
#include "core/Every.h"
#include "core/protocol/CarWashMessages.h"
#include "core/session/Actions.h"
#include "core/sync/CarWashSync.h"
#include "core/sync/StreamSettle.h"
#include "core/sync/WashMeasure.h"
#include "game/engine/CachedObject.h"
#include "game/SyncSystem.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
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
    void detach() override;
    void tick(SyncContext& ctx) override;
    void on_join(SyncContext& ctx, core::PlayerId id) override; // host
    std::string dump() const override;

  private:
    // Also the rate limit for both messages. The pressure goes out unreliable while it keeps changing and
    // once more when it stops.
    static constexpr double k_poll_interval = 0.2;
    // A client keeps its own gauge this long after its washing last used the pump.
    static constexpr double k_hold = 1.0;
    // The host paints a client's washing up to this share of the target; the rest comes with the finish.
    static constexpr std::uint8_t k_host_paint_cap = 90;

    struct Bay // client: one station as the host last sent it
    {
        core::Vec3 pos;
        core::WashBay host;
        RC::Unreal::FWeakObjectPtr station;
        core::NetId written{core::k_no_entity}; // the car the mod put in this station here
        core::NetId painted_car{core::k_no_entity};
        std::uint8_t painted{}; // percent of the host's progress already painted onto that replica
        int paint_failures{};
        core::NetId progress_logged{core::k_no_entity};
        int logged_pct{};
    };

    bool on_finish(RC::Unreal::UObject* station);
    std::vector<RC::Unreal::UObject*> stations(double now);
    core::WashBay read_bay(RC::Unreal::UObject* station,
                           const std::vector<std::pair<core::NetId, RC::Unreal::UObject*>>& cars);
    // host
    void host_tick(SyncContext& ctx);
    void host_pressure(SyncContext& ctx, RC::Unreal::UObject* wash);
    void on_used(core::PlayerId from, const core::CarWashUsedMsg& msg);
    void on_progress(core::PlayerId from, const core::CarWashProgressMsg& msg);
    RC::Unreal::UObject* hand_wash_station(RC::Unreal::UObject* car);
    core::ActionReply on_done(core::PlayerId from, core::NetId vehicle);
    void queue_done(RC::Unreal::UObject* station, RC::Unreal::UObject* car, core::NetId vehicle);
    // client
    void client_tick(SyncContext& ctx);
    void client_pressure(SyncContext& ctx, RC::Unreal::UObject* wash);
    void client_bay(SyncContext& ctx, Bay& bay, const std::vector<RC::Unreal::UObject*>& here);
    void client_start(Bay& bay, RC::Unreal::UObject* station, RC::Unreal::UObject* car);
    void client_paint(Bay& bay, RC::Unreal::UObject* replica, bool done);
    void client_done(Bay& bay);
    void on_shine(RC::Unreal::UObject* pistol, bool pressed);
    // strokes (CarWashStrokes.cpp)
    void on_brush(RC::Unreal::UObject* mesh, std::span<const core::WashPoint> points);
    void on_strokes(SyncContext& ctx, core::PlayerId from, const core::CarWashStrokesMsg& msg);
    void stroke_tick(SyncContext& ctx);
    void measure_tick(double now);
    core::NetId vehicle_of_mesh(RC::Unreal::UObject* mesh, RC::Unreal::UObject*& station);
    void on_car(const core::CarWashCarMsg& msg);
    void ask_done(SyncContext& ctx, core::NetId vehicle, const char* how);

    PlayerActions& m_actions;
    CustomerShare& m_customers;
    core::CarWashSync m_sync;
    bool m_brush_hooked{};
    CachedObject m_wash;
    std::vector<RC::Unreal::FWeakObjectPtr> m_stations;
    core::Every m_station_search{k_object_search_interval};
    core::Every m_poll{k_poll_interval};
    core::Every m_pressure_resend{5.0};
    core::StreamSettle m_pressure_stream; // host
    std::uint32_t m_pressure_seq{};       // host; never reset, the clients keep the last number they saw
    std::uint32_t m_pressure_seen{};      // client: the newest CarWashState applied
    core::WashMeasure m_measure;
    core::Every m_measure_poll{0.25};
    core::StrokeBatch m_stroke_batch;
    std::vector<core::CarWashStrokesMsg> m_stroke_out; // closed batches, sent on the next tick
    std::set<core::NetId> m_stroked;                   // cars another player's real strokes arrived for
    // The car the local spray last painted, looked up again every k_brush_lookup: the spray paints the same
    // car every frame. The mesh is compared only.
    static constexpr double k_brush_lookup = 0.25;
    RC::Unreal::UObject* m_brush_mesh{};
    RC::Unreal::FWeakObjectPtr m_brush_station;
    core::NetId m_brush_vehicle{core::k_no_entity};
    double m_brush_at{};
    double m_now{};
    std::size_t m_strokes_sent{};
    std::size_t m_strokes_drawn{};
    std::vector<Bay> m_bays;
    std::vector<core::NetId> m_asks;                    // client: cars to report, from the finish hook
    std::map<core::NetId, std::uint8_t> m_host_painted; // host: a client's progress painted on each car
    std::vector<core::CarWashCarMsg> m_done_out;        // host: finished bays, sent before the next poll
    std::optional<float> m_last_gauge;
    bool m_applying{};
    bool m_painting{};
    RC::Unreal::UObject* m_shine_logged{}; // client: the last car whose shift view was logged; compared only
    bool m_announced{};
    bool m_fallback_logged{};
    std::size_t m_sent{};
    std::size_t m_used{};
    std::size_t m_applied{};
    std::size_t m_finished{};
};

} // namespace gsscoop::game
