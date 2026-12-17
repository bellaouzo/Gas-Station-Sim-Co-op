#include "core/protocol/Protocol.h"
#include "SyncSystems.h"

#include <cstdint>
#include <string>

namespace gsscoop::game
{
namespace
{

using Config = platform::Config;

} // namespace

SyncSystems::SyncSystems(const platform::Config& config) : m_config(config)
{
    m_list = {
        // First, so a leaving player's record is taken before the items and tools hand over what it held.
        {&m_records, [](const Config&) { return true; }, false},
        {&m_economy.money, [](const Config& c) { return c.share_money; }, false},
        {&m_economy.loan, [](const Config& c) { return c.share_money; }, false},
        {&m_economy.bank_loan, [](const Config& c) { return c.share_money; }, false},
        {&m_economy.loan_biker, [](const Config& c) { return c.share_money; }, false},
        {&m_economy.stats, [](const Config& c) { return c.share_stats; }, false},
        {&m_economy.charts, [](const Config& c) { return c.share_stats; }, false},
        {&m_economy.clock, [](const Config& c) { return c.sync_time; }, false},
        {&m_shelves, [](const Config& c) { return c.share_shelves; }, false},
        {&m_warehouse, [](const Config& c) { return c.share_warehouse; }, false},
        {&m_fuel_tank, [](const Config& c) { return c.share_fuel_tank; }, false},
        // A client sees the host's tanker only with shared customers.
        {&m_fuel_valve, [](const Config& c) { return c.share_fuel_tank && c.share_customers; }, false},
        // A client's own tanker is skipped with shared customers, so its fuel orders go to the host's.
        {&m_fuel_orders, [](const Config& c) { return c.share_fuel_tank && c.share_customers; }, false},
        // Before the locks: both skip the interact key, and the first that does decides.
        {&m_driving.rides, [](const Config& c) { return c.share_vehicles; }, false},
        {&m_locks, [](const Config& c) { return c.lock_stations; }, false},
        {&m_nozzles, [](const Config& c) { return c.sync_players; }, false},
        {&m_wash_pistols, [](const Config& c) { return c.sync_players; }, false},
        {&m_driving.vehicles, [](const Config& c) { return c.share_vehicles; }, false},
        {&m_driving.dunes, [](const Config& c) { return c.share_vehicles; }, false},
        {&m_driving.fuel, [](const Config& c) { return c.share_vehicles; }, false},
        {&m_watch, [](const Config& c) { return c.sync_players; }, false},
        {&m_items, [](const Config& c) { return c.share_items; }, false},
        {&m_tools, [](const Config& c) { return c.share_items; }, false},
        {&m_gestures, [](const Config& c) { return c.sync_players; }, false},
        {&m_markers, [](const Config& c) { return c.sync_players; }, false},
        // Colours also mark players in the HUD, so they go with ShowOtherPlayers off too.
        {&m_styles, [](const Config&) { return true; }, false},
        {&m_chat, [](const Config&) { return true; }, false},
        // Replicas only replace customers the client no longer spawns itself.
        {&m_customers, [](const Config& c) { return c.share_customers; }, false},
        // Joiners get the cars' states after CustomerShare has sent the cars.
        {&m_vehicle_states, [](const Config& c) { return c.share_customers; }, false},
        {&m_moods, [](const Config& c) { return c.share_customers; }, false},
        {&m_hits, [](const Config& c) { return c.share_customers; }, false},
        {&m_money_popups, [](const Config& c) { return c.share_customers; }, false},
        {&m_fuel_tips, [](const Config& c) { return c.share_customers; }, false},
        // Popularity is the host's through the mirror; changes only a client's player causes go to the host.
        {&m_popularity, [](const Config& c) { return c.mirror_host_values; }, false},
        // The host's workers are copies here, like its customers.
        {&m_staff.freeze, [](const Config& c) { return c.share_customers; }, false},
        // The host's workers, where its own are posed from the host's or replaced by replicas.
        {&m_staff.share, [](const Config& c) { return c.share_customers; }, false},
        {&m_staff.stats, [](const Config& c) { return c.share_customers && c.mirror_host_values; }, false},
        // The PC's hiring and schedule tabs follow the host's workers.
        {&m_staff.plans, [](const Config& c) { return c.share_customers; }, false},
        {&m_notifications, [](const Config&) { return true; }, false},
        // The trunks of the host's cars; a client's own trunk rolls are skipped with shared customers.
        {&m_trunks, [](const Config& c) { return c.share_customers; }, false},
        {&m_checkout, [](const Config& c) { return c.share_customers && c.serve_host_customers; }, false},
        // Stopped before the customers, whose replica trucks it empties first.
        {&m_delivery, [](const Config& c) { return c.share_customers && c.share_warehouse; }, false},
        // Stopped before the customers, whose replica tankers it puts the hose back on.
        {&m_tanker_hose, [](const Config& c) { return c.share_customers; }, false},
        {&m_pallets, [](const Config& c) { return c.sync_players; }, false},
        // The trash and dirt customers leave; a client with the host's customers makes none of its own.
        {&m_litter, [](const Config& c) { return c.share_customers; }, false},
        // Bins fill from the same trash, so they follow the same switch.
        {&m_bins, [](const Config& c) { return c.share_customers; }, false},
        {&m_garbage_orders, [](const Config& c) { return c.share_customers; }, false},
        {&m_painting_orders, [](const Config& c) { return c.share_customers; }, false},
        // A client wears the register serving the host's customers.
        {&m_register_wear, [](const Config& c) { return c.share_customers; }, false},
        // And counts its checkouts in that register's totals.
        {&m_register_totals, [](const Config& c) { return c.share_customers; }, false},
        // The pump trash and the cars in the wash come from the host, like the litter.
        {&m_car_wash, [](const Config& c) { return c.share_customers; }, false},
        // The repair cars are the host's customers too.
        {&m_garage, [](const Config& c) { return c.share_customers; }, false},
        // Another player's minigame on those cars, under its puppet's name tag.
        {&m_repair_watch, [](const Config& c) { return c.share_customers && c.sync_players; }, false},
        // The lottery's tickets come from the host's customers, so its round is the host's.
        {&m_lottery, [](const Config& c) { return c.share_customers; }, false},
        {&m_field_mirror, [](const Config& c) { return c.mirror_host_values; }, false},
        // CallForward hooks only the calls its own switches allow.
        {&m_call_forward, [](const Config& c) { return c.replay_host_calls; }, true},
        {&m_building, [](const Config& c) { return c.share_building; }, false},
        {&m_placing, [](const Config& c) { return c.share_building; }, false},
        // A client's price reaches the others as the host's forwarded call.
        {&m_fuel_price, [](const Config& c) { return c.replay_host_calls; }, true},
        {&m_parts.toggles, [](const Config& c) { return c.share_doors; }, false},
        {&m_parts.walls, [](const Config& c) { return c.share_building; }, false},
        // Airbrush stickers are part of the station's look, like the wall paint.
        {&m_parts.player_decals, [](const Config& c) { return c.share_building; }, false},
        {&m_parts.wall_parts, [](const Config& c) { return c.share_building; }, false},
        {&m_parts.roof_floors, [](const Config& c) { return c.share_building; }, false},
        {&m_parts.queue_points, [](const Config& c) { return c.share_building; }, false},
        {&m_parts.register_styles, [](const Config& c) { return c.share_building; }, false},
        {&m_progress.quests, [](const Config&) { return true; }, false},
        {&m_progress.story, [](const Config&) { return true; }, false},
        {&m_progress.challenges, [](const Config&) { return true; }, false},
        // Features, tools and PC tabs the host unlocked; quests and the Host tools set them.
        {&m_progress.unlocks, [](const Config&) { return true; }, false},
        // The tutorial's jerry can, lockpick and warehouse key: one for every player.
        {&m_progress.key_pickups, [](const Config&) { return true; }, false},
        // Tools bought in PC Tools, like the trash bag: one for every player too.
        {&m_progress.key_buys, [](const Config&) { return true; }, false},
        // Sticker designs bought in the airbrush picker: one list for the station, in the host's save.
        {&m_decal_designs, [](const Config&) { return true; }, false},
        // Collectible cards placed in the level: the first to pick one up keeps it, and it goes for everyone.
        {&m_collectibles, [](const Config&) { return true; }, false},
        {&m_mail, [](const Config& c) { return c.mirror_host_values; }, false},
        // Clients skip their own event rolls with shared customers.
        {&m_station_events.events, [](const Config& c) { return c.share_customers; }, false},
        // Dennis comes from the host's event rolls, like the storm.
        {&m_station_events.dennis, [](const Config& c) { return c.share_customers; }, false},
        // Elvis too, while ClientAuthority skips the client's Event_Elvis_C.
        {&m_station_events.elvis, [](const Config& c) { return c.share_customers; }, false},
        // The thief event is skipped on clients with shared customers too; they show the host's note.
        {&m_station_events.thief, [](const Config& c) { return c.share_customers; }, false},
        {&m_actions, [](const Config&) { return true; }, false},
        // Compares what the systems above hold, so it goes last.
        {&m_desync, [](const Config&) { return true; }, false},
    };
    m_desync.on_resync(
        [this](SyncContext& ctx, core::PlayerId player, std::uint8_t parts) { resync(ctx, player, parts); });
    m_customers.also_animate([this](core::EntityHandle pawn) {
        const core::NetId worker = m_staff.share.worker_id(pawn);
        return worker != core::k_no_entity ? worker : m_station_events.dennis.dennis_id(pawn);
    });
    m_router.on_fault([this](core::MsgType type, const std::string& owner) { route_fault(type, owner); });
    m_router.owner("EntityRegistry");
    m_router.on<core::EntityBindMsg>(
        [this](SyncContext&, core::PlayerId, const core::EntityBindMsg& m) { m_entities.on_bind(m); });
    m_router.on<core::EntityGoneMsg>(
        [this](SyncContext&, core::PlayerId, const core::EntityGoneMsg& m) { m_entities.on_gone(m.id); });
    m_router.on<core::EntitiesSyncedMsg>(
        [this](SyncContext&, core::PlayerId, const core::EntitiesSyncedMsg& m) { m_entities.on_synced(m.count); });
    m_part_received = m_profile.add_part("messages received");
    m_part_puppets = m_profile.add_part("PuppetManager");
    m_part_entities = m_profile.add_part("EntityRegistry");
    m_part_sending = m_profile.add_part("sending");
    m_part_hooks = m_profile.add_part("hook callbacks");
    for (Entry& e : m_list)
    {
        e.name = system_name(*e.system);
        m_router.owner(e.name);
        e.system->routes(m_router);
        e.part = m_profile.add_part(e.name);
    }
}

} // namespace gsscoop::game
