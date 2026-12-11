#pragma once
// Gas station fuel ordered on a client. Its game pays from the shared wallet and leaves the fuel pending,
// but no tanker comes on a client, whose spawn tick is skipped. The client takes the fuel out and sends it
// to the host, which adds it to its own pending fuel and queues its tanker; what is still pending after a
// while is poured straight into the tank (docs/systems/fuel.md). Airport fuel stays local. Game thread only.
#include "core/Every.h"
#include "core/protocol/FuelMessages.h"
#include "core/sync/FuelOrderSync.h"
#include "FuelTank.h"
#include "game/mirror/MirrorTargets.h"
#include "game/shop/delivery/DeliveryQueue.h"
#include "game/shop/delivery/OrderProbe.h"
#include "game/SyncSystem.h"

#include <optional>
#include <string>

namespace RC::Unreal
{
class UObject;
}

namespace gsscoop::game
{

class FuelOrderForward final : public SyncSystem
{
  public:
    void install(HookRegistry& hooks) override;
    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    void stop() override;
    void tick(SyncContext& ctx) override;
    std::string dump() const override;

  private:
    RC::Unreal::UObject* pending_fuel(double now);
    void on_order(RC::Unreal::UObject* widget);                                            // client
    void watch(SyncContext& ctx);                                                          // client
    void on_forwarded(SyncContext& ctx, core::PlayerId from, const core::FuelOrderMsg& m); // host
    void follow_pending(SyncContext& ctx);                                                 // host
    // host: the litres that went into the tank, or nothing while the tank can't be read
    std::optional<float> pour(core::PlayerId player, float litres, RC::Unreal::UObject* pending, double now);

    SingletonCache m_singletons;
    FuelTank m_tank;
    DeliveryQueue m_tanker{"fuel", "/Game/Blueprints/Vehicles/OilTruck_BP.OilTruck_BP_C", "fuel tanker"}; // host
    OrderProbe m_probe;                                                                                   // host
    core::HeldFuel m_held;                                                                                // host
    std::optional<float> m_baseline; // client: the pending fuel before this player's order
    double m_now{};
    double m_watch_until{};
    core::Every m_check{0.5};
    bool m_suppressed{};
    bool m_watching{};
    bool m_forwarded{};
    bool m_told_waiting{}; // host
};

} // namespace gsscoop::game
