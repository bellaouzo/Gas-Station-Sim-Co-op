#pragma once
// Every synced game system: hooks installed once, started and stopped with each session, ticked
// and fed the session's events. Game thread only.
#include "core/Faults.h"
#include "core/PerfWindow.h"
#include "core/protocol/ActionMessages.h"
#include "core/protocol/SessionMessages.h"
#include "core/session/NetWindow.h"
#include "core/session/Session.h"
#include "core/TickProfile.h"
#include "game/building/BuildingShare.h"
#include "game/building/DecalDesignShare.h"
#include "game/building/PlacementShare.h"
#include "game/building/PlayerDecalShare.h"
#include "game/building/QueuePointShare.h"
#include "game/building/RegisterStyleShare.h"
#include "game/building/RoofFloorShare.h"
#include "game/building/ToggleShare.h"
#include "game/building/WallPaintShare.h"
#include "game/building/WallSwapShare.h"
#include "game/customers/ClientAuthority.h"
#include "game/customers/CustomerHits.h"
#include "game/customers/CustomerMoods.h"
#include "game/customers/CustomerShare.h"
#include "game/customers/QueueNotifications.h"
#include "game/customers/TrunkShare.h"
#include "game/customers/VehicleStateShare.h"
#include "game/customers/WorkerFreeze.h"
#include "game/customers/WorkerPlans.h"
#include "game/customers/WorkerShare.h"
#include "game/customers/WorkerStats.h"
#include "game/economy/BankLoanShare.h"
#include "game/economy/ChartShare.h"
#include "game/economy/ClockShare.h"
#include "game/economy/LoanBikerShare.h"
#include "game/economy/LoanShare.h"
#include "game/economy/MoneyPopups.h"
#include "game/economy/MoneyShare.h"
#include "game/economy/PopularityShare.h"
#include "game/economy/StatsShare.h"
#include "game/engine/EntityRegistry.h"
#include "game/events/DennisShare.h"
#include "game/events/ElvisShare.h"
#include "game/events/EventShare.h"
#include "game/events/ThiefShare.h"
#include "game/items/CollectibleShare.h"
#include "game/items/ItemShare.h"
#include "game/items/ToolCarry.h"
#include "game/maintenance/BinShare.h"
#include "game/maintenance/CarWashShare.h"
#include "game/maintenance/GarageShare.h"
#include "game/maintenance/GarbageOrders.h"
#include "game/maintenance/LitterShare.h"
#include "game/maintenance/PaintingOrders.h"
#include "game/maintenance/RegisterWearShare.h"
#include "game/maintenance/RepairWatch.h"
#include "game/maintenance/WashPistolShare.h"
#include "game/mirror/CallForward.h"
#include "game/mirror/FieldMirror.h"
#include "game/Notices.h"
#include "game/players/GestureShare.h"
#include "game/players/MarkerShare.h"
#include "game/players/PuppetManager.h"
#include "game/players/StyleShare.h"
#include "game/quests/ChallengeShare.h"
#include "game/quests/KeyBuyShare.h"
#include "game/quests/KeyPickupShare.h"
#include "game/quests/MailShare.h"
#include "game/quests/QuestShare.h"
#include "game/quests/UnlockShare.h"
#include "game/session/DesyncCheck.h"
#include "game/session/PlayerRecords.h"
#include "game/shop/checkout/CheckoutWatch.h"
#include "game/shop/checkout/RegisterTotalsShare.h"
#include "game/shop/checkout/RemoteCheckout.h"
#include "game/shop/delivery/DeliveryShare.h"
#include "game/shop/delivery/PalletCarry.h"
#include "game/shop/FuelOrderForward.h"
#include "game/shop/FuelPriceShare.h"
#include "game/shop/FuelTankShare.h"
#include "game/shop/FuelTips.h"
#include "game/shop/FuelValve.h"
#include "game/shop/LotteryShare.h"
#include "game/shop/NozzleShare.h"
#include "game/shop/ShelfShare.h"
#include "game/shop/StationLocks.h"
#include "game/shop/TankerHose.h"
#include "game/shop/WarehouseShare.h"
#include "game/story/StoryShare.h"
#include "game/ui/chat/ChatShare.h"
#include "game/vehicles/DuneShare.h"
#include "game/vehicles/RideShare.h"
#include "game/vehicles/VehicleFuelShare.h"
#include "game/vehicles/VehicleShare.h"
#include "platform/Config.h"
#include "PlayerActions.h"
#include "SyncSystem.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace RC::Unreal
{
class UObject;
class UWorld;
} // namespace RC::Unreal

namespace gsscoop::game
{

class HookRegistry;

class SyncSystems
{
  public:
    // config must outlive this; only its feature flags are read
    explicit SyncSystems(const platform::Config& config);

    void install(HookRegistry& hooks, bool suppress_client_logic);
    // before the hooks go: the lock callbacks read the registry, and the world may already be gone
    void detach();

    // suppressed: this client skips its own customers and shows the host's instead
    void start(core::Session& session, bool suppressed, double now);
    void stop();
    void set_suppressing(bool active) { m_authority.set_active(active); }

    // every frame while a session runs
    void update(RC::Unreal::UWorld* world, RC::Unreal::UObject* local_pawn, double now);
    void tick(core::Session& session, double now);
    // false if no sync system takes this event
    bool apply(core::Session& session, const core::SessionEvent& event, double now);
    // Sends what hooks queued since the last tick, if anything.
    void flush_queued(core::Session& session)
    {
        if (m_out.size() != 0)
        {
            m_out.flush(session);
        }
    }

    // session is null without one; done then gets TimedOut
    void request_action(core::Session* session, core::ActionId action, core::NetId entity, core::Bytes args,
                        core::ActionDone done, double now);

    EntityRegistry& entities() { return m_entities; }
    BuildingShare& building() { return m_building; }
    const PuppetManager& puppets() const { return m_puppets; }
    ChatShare& chat() { return m_chat; }
    const ChatShare& chat() const { return m_chat; }
    core::ActionHost& action_host() { return m_actions.host(); }
    std::vector<NameTag> name_tags() const;
    std::vector<MarkerTag> markers(double now) const { return m_markers.markers(now); }
    // The marker key went down.
    void request_marker() { m_markers.request(); }
    // Host: what clients still carry that a save made now would miss, joined with commas; empty for nothing.
    std::string unsaved() const;
    // messages for the local player raised since the last call
    std::vector<Notice> take_notices() { return m_notices.take(); }

    // puppets a loaded save brought back; runs with or without a session
    // world_records: a co-op world's player records file, empty for a plain save
    void on_load_map(const std::string& world_slot, const std::filesystem::path& world_records)
    {
        m_puppets.sweep_after_load();
        m_records.on_load_map(world_slot, world_records);
    }
    // the game finished a save; runs with or without a session
    void on_game_saved() { m_records.on_game_saved(); }
    bool puppet_sweep_due() const { return m_puppets.sweep_due(); }
    void sweep_puppets(double now) { m_puppets.sweep_leftovers(now); }

    // Writes the entity table and every system's state to the log. session is null without one.
    void dump_state(const core::Session* session, double now) const;

  private:
    using Gate = bool (*)(const platform::Config&);

    // A system that throws this many frames in a row is left out for the rest of the session.
    static constexpr std::uint32_t k_fault_limit = 300;

    struct Entry
    {
        SyncSystem* system;
        Gate on;               // started only while this is true
        bool always_installed; // hooks installed even while switched off
        core::TickProfile::Part part{};
        std::string name;
        core::FaultCounter update_faults{k_fault_limit};
        core::FaultCounter tick_faults{k_fault_limit};
        bool off{}; // no update or tick until the next session; its hooks and messages still run
    };

    SyncContext context(const core::Session& session, double now);
    void switch_off(Entry& e, const std::string& why);
    void route_fault(core::MsgType type, const std::string& owner);
    void end_frame(double now);
    void joined(SyncContext& ctx, const core::PlayerInfo& player);
    void left(SyncContext& ctx, const core::ev::RemoteLeft& e);
    // host: sends one player these digest parts again, like joined() does without adding a puppet
    void resync(SyncContext& ctx, core::PlayerId player, std::uint8_t parts);

    const platform::Config& m_config;
    Notices m_notices;
    ClientAuthority m_authority;
    EntityRegistry m_entities;
    PuppetManager m_puppets;
    PlayerActions m_actions;
    MoneyShare m_money;
    LoanShare m_loan{m_actions, m_notices};
    BankLoanShare m_bank_loan{m_actions, m_notices};
    LoanBikerShare m_loan_biker;
    StatsShare m_stats;
    ChartShare m_charts;
    ClockShare m_clock;
    ShelfShare m_shelves;
    WarehouseShare m_warehouse;
    FuelTankShare m_fuel_tank;
    FuelValve m_fuel_valve{m_actions};
    FuelOrderForward m_fuel_orders;
    StationLocks m_locks;
    NozzleShare m_nozzles{m_locks};
    WashPistolShare m_wash_pistols{m_locks};
    VehicleShare m_vehicles{m_locks, m_puppets};
    DuneShare m_dunes;
    VehicleFuelShare m_vehicle_fuel;
    RideShare m_rides{m_actions, m_vehicles, m_puppets, m_notices};
    CheckoutWatch m_watch{m_puppets};
    ItemShare m_items;
    ToolCarry m_tools{m_puppets};
    GestureShare m_gestures{m_puppets, m_watch};
    MarkerShare m_markers{m_puppets};
    StyleShare m_styles{m_config, m_puppets};
    ChatShare m_chat{m_config};
    // Only keeps m_trunks and m_collectibles, made further down.
    PlayerRecords m_records{m_actions, m_puppets, m_items, m_tools, m_trunks, m_collectibles};
    CustomerShare m_customers;
    VehicleStateShare m_vehicle_states{m_actions, m_customers};
    CustomerMoods m_moods{m_customers};
    CustomerHits m_hits{m_actions, m_customers};
    MoneyPopups m_money_popups;
    FuelTips m_fuel_tips;
    PopularityShare m_popularity{m_actions};
    WorkerFreeze m_workers;
    WorkerShare m_worker_share;
    WorkerStats m_worker_stats{m_worker_share};
    WorkerPlans m_worker_plans{m_actions, m_worker_share, m_notices};
    QueueNotifications m_notifications{m_config, m_customers};
    TrunkShare m_trunks{m_actions, m_customers, m_notices};
    RemoteCheckout m_checkout{m_actions, m_customers, m_puppets, m_items};
    DeliveryShare m_delivery{m_actions, m_customers, m_warehouse, m_notices};
    TankerHose m_tanker_hose{m_customers};
    PalletCarry m_pallets{m_puppets};
    LitterShare m_litter{m_actions, m_items};
    BinShare m_bins{m_actions, m_notices};
    GarbageOrders m_garbage_orders{m_actions, m_notices, m_delivery};
    PaintingOrders m_painting_orders{m_actions, m_notices, m_delivery};
    RegisterWearShare m_register_wear;
    RegisterTotalsShare m_register_totals;
    CarWashShare m_car_wash{m_actions, m_customers};
    GarageShare m_garage{m_actions, m_customers};
    RepairWatch m_repair_watch{m_puppets, m_garage};
    LotteryShare m_lottery{m_actions};
    FieldMirror m_field_mirror{m_config, m_worker_share};
    CallForward m_call_forward{m_config, m_customers};
    BuildingShare m_building{m_actions, m_notices};
    PlacementShare m_placing{m_actions};
    FuelPriceShare m_fuel_price{m_actions};
    ToggleShare m_toggles{m_actions};
    WallPaintShare m_walls;
    PlayerDecalShare m_player_decals{m_actions};
    WallSwapShare m_wall_parts{m_actions};
    RoofFloorShare m_roof_floors{m_actions};
    QueuePointShare m_queue_points{m_actions};
    RegisterStyleShare m_register_styles{m_actions};
    QuestShare m_quests{{&m_money, &m_shelves, &m_charts}};
    StoryShare m_story{m_customers};
    ChallengeShare m_challenges;
    UnlockShare m_unlocks;
    KeyPickupShare m_key_pickups{m_notices};
    KeyBuyShare m_key_buys{m_notices};
    DecalDesignShare m_decal_designs;
    CollectibleShare m_collectibles{m_actions, m_notices};
    MailShare m_mail;
    EventShare m_events;
    DennisShare m_dennis{m_actions, m_customers, m_puppets};
    ElvisShare m_elvis;
    ThiefShare m_thief;
    DesyncCheck m_desync{m_money, m_clock, m_shelves, m_warehouse, m_fuel_tank, m_building};
    // In tick order; stopped in reverse.
    std::vector<Entry> m_list;
    SyncRouter m_router;
    std::map<std::uint8_t, core::FaultCounter> m_route_faults; // by message type
    core::FaultCounter m_puppet_faults;
    core::FaultCounter m_entity_faults;
    double m_now{};
    core::Outbox m_out;
    core::TickProfile m_profile;
    core::TickProfile::Part m_part_puppets{};
    core::TickProfile::Part m_part_entities{};
    core::TickProfile::Part m_part_received{};
    // the received message that took longest to handle this frame, for the slow frame line
    core::MsgType m_slowest_message{};
    double m_slowest_message_time{};
    core::TickProfile::Part m_part_sending{};
    core::TickProfile::Part m_part_hooks{};
    core::PerfWindow m_window;
    core::NetWindow m_net_window;
    HookRegistry* m_hooks{};
    double m_last_tick{};
    bool m_suppressed{};
};

} // namespace gsscoop::game
