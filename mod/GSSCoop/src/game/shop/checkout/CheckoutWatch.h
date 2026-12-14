#pragma once
// Other players' checkouts and fill-ups, item by item (docs/systems/shop.md and fuel.md, "watching").
// The player at a register or pump streams what its minigame shows and the host relays it. Everyone
// else shows the products on their own copy of the counter, the counters or litres under that player's
// name tag, and turns the player's puppet to face the station. Nothing here pays, counts stock or
// touches a real checkout. Game thread only.
#include "BeltCopies.h"
#include "BeltMotion.h"
#include "core/Every.h"
#include "core/protocol/WatchMessages.h"
#include "core/sync/CheckoutFeed.h"
#include "core/sync/CheckoutView.h"
#include "game/SyncSystem.h"
#include "WatchReads.h"

#include <set>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class EntityRegistry;
class PuppetManager;

class CheckoutWatch final : public SyncSystem
{
  public:
    explicit CheckoutWatch(PuppetManager& puppets) : m_puppets(puppets) {}

    void routes(SyncRouter& router) override;
    void start(SyncContext& ctx) override;
    // Removes every copy and lets the puppets turn freely again.
    void stop() override;

    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* pawn, double now) override;
    void tick(SyncContext& ctx) override;
    void on_left(SyncContext& ctx, core::PlayerId id) override;
    void dump_state(std::vector<std::string>& out, double now) const override;

    // The line under the player's name tag; empty while it isn't at a register or pump.
    std::string activity(core::PlayerId id) const { return m_running ? m_view.activity(id) : std::string{}; }
    // Who is at a register or pump.
    const core::CheckoutView& view() const { return m_view; }

  private:
    void on_event(SyncContext& ctx, core::PlayerId from, const core::CheckoutEventMsg& msg);
    void on_items(SyncContext& ctx, core::PlayerId from, const core::CheckoutItemsMsg& msg);
    void on_fuel(SyncContext& ctx, core::PlayerId from, const core::FuelProgressMsg& msg);
    void apply(const std::vector<core::BeltChange>& changes);
    void read_mine(RC::Unreal::UObject* pawn, double now);
    void log_sent(const std::vector<core::CheckoutEventMsg>& events);
    void face_stations();
    void run_belts(double now);
    void stand_behind(core::PlayerId id, RC::Unreal::UObject* station, core::NetId station_id);
    std::string station_name(core::NetId id) const;

    PuppetManager& m_puppets;
    EntityRegistry* m_entities{};
    bool m_layout_ok{};

    core::CheckoutFeed m_feed;
    core::FuelFeed m_fuel_feed;
    watch::FillReader m_fills;
    core::Every m_belt_read{core::CheckoutFeed::k_interval};
    core::Every m_fuel_read{core::FuelFeed::k_interval};
    std::vector<core::CheckoutEventMsg> m_out_events;
    std::vector<core::CheckoutItemsMsg> m_out_poses;
    std::vector<core::FuelProgressMsg> m_out_fuel;
    core::NetId m_sending{core::k_no_entity}; // the register this player's checkout was last logged at

    core::CheckoutView m_view;
    BeltCopies m_copies;
    BeltMotion m_motion;
    std::set<core::PlayerId> m_facing;
    std::set<core::PlayerId> m_standing;
    std::set<core::NetId> m_no_spot; // logged once each
};

} // namespace gsscoop::game
