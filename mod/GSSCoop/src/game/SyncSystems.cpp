#include "SyncSystems.h"

#include "common/Platform.h"
#include "core/DumpText.h"
#include "core/protocol/Protocol.h"
#include "core/session/NetStats.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"

#include <exception>
#include <format>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <variant>

namespace gsscoop::game
{
namespace
{

using Config = platform::Config;

// station actors every later sync system refers to; native class names, subclasses included
constexpr const wchar_t* k_shared_actor_classes[] = {L"Shelf",   L"FuelStation", L"CashShop",       L"TrashBin",
                                                     L"CarLift", L"Computer",    L"CarWashStation", L"PlayerVehicle"};

// "class gsscoop::game::ShelfShare" as "ShelfShare"
std::string system_name(const SyncSystem& system)
{
    const std::string_view name = typeid(system).name();
    const auto colon = name.rfind(':');
    return std::string(colon == std::string_view::npos ? name : name.substr(colon + 1));
}

// Runs one part so a throw from it ends neither the frame nor the others' turn. False when it has now
// failed too often in a row to be run again.
template <class Fn>
bool contained(core::FaultCounter& faults, std::string_view name, const char* what, double now, Fn&& fn)
{
    try
    {
        fn();
        faults.passed();
        return true;
    }
    catch (...)
    {
        const auto report = faults.failed(now);
        if (report.log)
        {
            log_error("session",
                      std::format("{} {} failed: {}", name, what, core::fault_text(core::current_error(), report)));
        }
        return !report.gave_up;
    }
}

// For the rare calls, where every failure gets its line.
template <class Fn> void attempt(std::string_view name, const char* what, Fn&& fn)
{
    try
    {
        fn();
    }
    catch (...)
    {
        log_error("session", std::format("{} {} failed: {}", name, what, core::current_error()));
    }
}

// seconds since the last take()
class Lap
{
  public:
    double take()
    {
        const double now = platform::now_seconds();
        return now - std::exchange(m_at, now);
    }

  private:
    double m_at{platform::now_seconds()};
};

} // namespace

SyncSystems::SyncSystems(const platform::Config& config) : m_config(config)
{
    m_list = {
        // First, so a leaving player's record is taken before the items and tools hand over what it held.
        {&m_records, [](const Config&) { return true; }, false},
        {&m_money, [](const Config& c) { return c.share_money; }, false},
        {&m_loan, [](const Config& c) { return c.share_money; }, false},
        {&m_bank_loan, [](const Config& c) { return c.share_money; }, false},
        {&m_loan_biker, [](const Config& c) { return c.share_money; }, false},
        {&m_stats, [](const Config& c) { return c.share_stats; }, false},
        {&m_charts, [](const Config& c) { return c.share_stats; }, false},
        {&m_clock, [](const Config& c) { return c.sync_time; }, false},
        {&m_shelves, [](const Config& c) { return c.share_shelves; }, false},
        {&m_warehouse, [](const Config& c) { return c.share_warehouse; }, false},
        {&m_fuel_tank, [](const Config& c) { return c.share_fuel_tank; }, false},
        // A client sees the host's tanker only with shared customers.
        {&m_fuel_valve, [](const Config& c) { return c.share_fuel_tank && c.share_customers; }, false},
        // A client's own tanker is skipped with shared customers, so its fuel orders go to the host's.
        {&m_fuel_orders, [](const Config& c) { return c.share_fuel_tank && c.share_customers; }, false},
        // Before the locks: both skip the interact key, and the first that does decides.
        {&m_rides, [](const Config& c) { return c.share_vehicles; }, false},
        {&m_locks, [](const Config& c) { return c.lock_stations; }, false},
        {&m_nozzles, [](const Config& c) { return c.sync_players; }, false},
        {&m_wash_pistols, [](const Config& c) { return c.sync_players; }, false},
        {&m_vehicles, [](const Config& c) { return c.share_vehicles; }, false},
        {&m_dunes, [](const Config& c) { return c.share_vehicles; }, false},
        {&m_vehicle_fuel, [](const Config& c) { return c.share_vehicles; }, false},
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
        {&m_workers, [](const Config& c) { return c.share_customers; }, false},
        // The host's workers, where its own are posed from the host's or replaced by replicas.
        {&m_worker_share, [](const Config& c) { return c.share_customers; }, false},
        {&m_worker_stats, [](const Config& c) { return c.share_customers && c.mirror_host_values; }, false},
        // The PC's hiring and schedule tabs follow the host's workers.
        {&m_worker_plans, [](const Config& c) { return c.share_customers; }, false},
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
        {&m_toggles, [](const Config& c) { return c.share_doors; }, false},
        {&m_walls, [](const Config& c) { return c.share_building; }, false},
        // Airbrush stickers are part of the station's look, like the wall paint.
        {&m_player_decals, [](const Config& c) { return c.share_building; }, false},
        {&m_wall_parts, [](const Config& c) { return c.share_building; }, false},
        {&m_roof_floors, [](const Config& c) { return c.share_building; }, false},
        {&m_queue_points, [](const Config& c) { return c.share_building; }, false},
        {&m_register_styles, [](const Config& c) { return c.share_building; }, false},
        {&m_quests, [](const Config&) { return true; }, false},
        {&m_story, [](const Config&) { return true; }, false},
        {&m_challenges, [](const Config&) { return true; }, false},
        // Features, tools and PC tabs the host unlocked; quests and the Host tools set them.
        {&m_unlocks, [](const Config&) { return true; }, false},
        // The tutorial's jerry can, lockpick and warehouse key: one for every player.
        {&m_key_pickups, [](const Config&) { return true; }, false},
        // Tools bought in PC Tools, like the trash bag: one for every player too.
        {&m_key_buys, [](const Config&) { return true; }, false},
        // Sticker designs bought in the airbrush picker: one list for the station, in the host's save.
        {&m_decal_designs, [](const Config&) { return true; }, false},
        // Collectible cards placed in the level: the first to pick one up keeps it, and it goes for everyone.
        {&m_collectibles, [](const Config&) { return true; }, false},
        {&m_mail, [](const Config& c) { return c.mirror_host_values; }, false},
        // Clients skip their own event rolls with shared customers.
        {&m_events, [](const Config& c) { return c.share_customers; }, false},
        // Dennis comes from the host's event rolls, like the storm.
        {&m_dennis, [](const Config& c) { return c.share_customers; }, false},
        // Elvis too, while ClientAuthority skips the client's Event_Elvis_C.
        {&m_elvis, [](const Config& c) { return c.share_customers; }, false},
        // The thief event is skipped on clients with shared customers too; they show the host's note.
        {&m_thief, [](const Config& c) { return c.share_customers; }, false},
        {&m_actions, [](const Config&) { return true; }, false},
        // Compares what the systems above hold, so it goes last.
        {&m_desync, [](const Config&) { return true; }, false},
    };
    m_desync.on_resync(
        [this](SyncContext& ctx, core::PlayerId player, std::uint8_t parts) { resync(ctx, player, parts); });
    m_customers.also_animate([this](core::EntityHandle pawn) {
        const core::NetId worker = m_worker_share.worker_id(pawn);
        return worker != core::k_no_entity ? worker : m_dennis.dennis_id(pawn);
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

std::vector<NameTag> SyncSystems::name_tags() const
{
    std::vector<NameTag> tags = m_puppets.name_tags();
    for (NameTag& tag : tags)
    {
        tag.activity = m_watch.activity(tag.id);
        if (tag.activity.empty())
        {
            tag.activity = m_repair_watch.activity(tag.id);
        }
    }
    return tags;
}

void SyncSystems::install(HookRegistry& hooks, bool suppress_client_logic)
{
    m_hooks = &hooks;
    if (suppress_client_logic)
    {
        m_authority.install(hooks);
    }
    m_puppets.install(hooks);
    for (const Entry& e : m_list)
    {
        if (e.always_installed || e.on(m_config))
        {
            e.system->install(hooks);
        }
    }
}

void SyncSystems::detach()
{
    for (const Entry& e : m_list)
    {
        e.system->detach();
    }
}

SyncContext SyncSystems::context(const core::Session& session, double now)
{
    return SyncContext{session, m_entities, session.role(), now, m_out, m_suppressed};
}

void SyncSystems::start(core::Session& session, bool suppressed, double now)
{
    m_out.clear();
    m_profile.reset();
    m_window.reset();
    m_net_window.reset();
    m_last_tick = 0.0;
    if (m_hooks)
    {
        m_hooks->take_frame();
        m_hooks->take_window();
    }
    m_suppressed = suppressed;
    m_now = now;
    m_route_faults.clear();
    m_puppet_faults.reset();
    m_entity_faults.reset();
    SyncContext ctx = context(session, now);
    m_entities.start(ctx.role);
    PuppetManager::check_layout("game");
    for (Entry& e : m_list)
    {
        e.update_faults.reset();
        e.tick_faults.reset();
        e.off = false;
        if (!e.on(m_config))
        {
            continue;
        }
        try
        {
            e.system->start(ctx);
        }
        catch (...)
        {
            switch_off(e, "failed to start: " + core::current_error());
        }
    }
    if (ctx.role == core::Role::Host)
    {
        for (const auto* cls : k_shared_actor_classes)
        {
            m_entities.track_all_of(cls);
        }
        m_entities.take_outgoing(); // nobody has joined yet; joiners get the snapshot
    }
}

void SyncSystems::stop()
{
    for (const Entry& e : m_list)
    {
        if (const std::string line = e.system->dump(); !line.empty())
        {
            log_verbose("session", line);
        }
    }
    // The checkout goes before the customers: it takes the replicas out of the register queues.
    for (auto it = m_list.rbegin(); it != m_list.rend(); ++it)
    {
        // One that throws must not leave the others running, with their blocks on and no session.
        try
        {
            it->system->stop();
        }
        catch (const std::exception& e)
        {
            log_error("session", std::format("{} failed to stop: {}", system_name(*it->system), e.what()));
        }
    }
    m_puppets.clear();
    m_entities.stop();
    m_out.clear();
}

std::string SyncSystems::unsaved() const
{
    std::string out;
    for (const Entry& e : m_list)
    {
        if (std::string part = e.system->unsaved(); !part.empty())
        {
            out += (out.empty() ? "" : ", ") + part;
        }
    }
    return out;
}

void SyncSystems::update(RC::Unreal::UWorld* world, RC::Unreal::UObject* local_pawn, double now)
{
    const HookRegistry::OwnWork own;
    Lap lap;
    contained(m_puppet_faults, "PuppetManager", "update", now, [&] { m_puppets.update(world, local_pawn, now); });
    m_profile.add(m_part_puppets, lap.take());
    for (Entry& e : m_list)
    {
        if (!e.off &&
            !contained(e.update_faults, e.name, "update", now, [&] { e.system->update(world, local_pawn, now); }))
        {
            switch_off(e, std::format("its update failed {} frames in a row", k_fault_limit));
        }
        m_profile.add(e.part, lap.take());
    }
}

void SyncSystems::switch_off(Entry& e, const std::string& why)
{
    e.off = true;
    log_error("session",
              std::format("{} is switched off until this session ends ({}); the other systems carry on", e.name, why));
    m_notices.add(std::format("Part of co-op stopped working ({}). The log has the details", e.name),
                  core::ToastKind::Error);
}

void SyncSystems::route_fault(core::MsgType type, const std::string& owner)
{
    const auto report = m_route_faults[static_cast<std::uint8_t>(type)].failed(m_now);
    if (report.log)
    {
        log_error("session",
                  std::format("{} failed to handle {}: {}", owner, core::msg_type_name(static_cast<std::uint8_t>(type)),
                              core::fault_text(core::current_error(), report)));
    }
}

void SyncSystems::tick(core::Session& session, double now)
{
    SyncContext ctx = context(session, now);
    const HookRegistry::OwnWork own;
    Lap lap;
    contained(m_entity_faults, "EntityRegistry", "tick", now, [&] {
        m_entities.tick(now);
        for (const auto& msg : m_entities.take_outgoing())
        {
            m_out.broadcast(msg);
        }
    });
    m_profile.add(m_part_entities, lap.take());
    for (Entry& e : m_list)
    {
        if (!e.off && !contained(e.tick_faults, e.name, "tick", now, [&] { e.system->tick(ctx); }))
        {
            switch_off(e, std::format("its tick failed {} frames in a row", k_fault_limit));
        }
        m_profile.add(e.part, lap.take());
    }
    m_out.flush(session);
    m_profile.add(m_part_sending, lap.take());
    end_frame(now);
    if (const auto net = m_net_window.report(session.stats(), now))
    {
        log_info("perf", *net);
    }
}

// The hooks' time is the game's calls since the last frame, so it is taken here rather than lapped.
void SyncSystems::end_frame(double now)
{
    const HookRegistry::FrameTime hooks = m_hooks ? m_hooks->take_frame() : HookRegistry::FrameTime{};
    m_profile.add(m_part_hooks, hooks.seconds);
    if (!hooks.top.empty())
    {
        m_profile.note(m_part_hooks, std::format("{:.1f} ms in {}", hooks.top_seconds * 1000.0, hooks.top));
    }
    if (m_slowest_message_time >= 0.001)
    {
        m_profile.note(m_part_received, std::format("{:.1f} ms in {}", m_slowest_message_time * 1000.0,
                                                    core::msg_type_name(static_cast<std::uint8_t>(m_slowest_message))));
    }
    m_slowest_message_time = 0.0;
    if (const auto slow = m_profile.end_frame(now))
    {
        log_info("perf", *slow);
    }
    if (m_last_tick > 0.0)
    {
        m_window.frame(now, now - m_last_tick, hooks.seconds, hooks.checked, hooks.top, hooks.top_seconds);
    }
    m_last_tick = now;
    if (m_window.due(now))
    {
        log_info("perf", m_window.report(now, m_hooks ? m_hooks->take_window() : std::vector<core::HookTime>{}));
    }
}

bool SyncSystems::apply(core::Session& session, const core::SessionEvent& event, double now)
{
    SyncContext ctx = context(session, now);
    m_now = now;
    const HookRegistry::OwnWork own;
    Lap lap;
    bool taken = true;
    if (const auto* r = std::get_if<core::ev::Received>(&event))
    {
        const double before = platform::now_seconds();
        m_router.route(ctx, ctx.role, r->from, *r->msg);
        if (const double took = platform::now_seconds() - before; took > m_slowest_message_time)
        {
            m_slowest_message_time = took;
            m_slowest_message = core::type_of(*r->msg);
        }
    }
    else if (const auto* j = std::get_if<core::ev::RemoteJoined>(&event))
    {
        if (j->rejoined)
        {
            log_info("session", std::format("player {} ({}) is back", j->player.id, j->player.name));
        }
        joined(ctx, j->player);
    }
    else if (const auto* l = std::get_if<core::ev::RemoteLeft>(&event))
    {
        left(ctx, *l);
    }
    else if (const auto* released = std::get_if<core::ev::SlotReleased>(&event))
    {
        m_records.on_slot_released(*released);
    }
    else if (const auto* t = std::get_if<core::ev::RemoteTransform>(&event))
    {
        if (m_config.sync_players)
        {
            m_puppets.push(t->transform, now);
        }
    }
    else
    {
        taken = false;
    }
    // Sent before the next event, so a broadcast never reaches a player who joins after it.
    m_out.flush(session);
    m_profile.add(m_part_received, lap.take());
    return taken;
}

void SyncSystems::request_action(core::Session* session, core::ActionId action, core::NetId entity, core::Bytes args,
                                 core::ActionDone done, double now)
{
    m_actions.request(session, m_out, action, entity, std::move(args), std::move(done), now);
}

void SyncSystems::joined(SyncContext& ctx, const core::PlayerInfo& player)
{
    m_puppets.add(player);
    if (ctx.role != core::Role::Host)
    {
        return;
    }
    for (const auto& msg : m_entities.snapshot())
    {
        m_out.to_player(player.id, msg);
    }
    for (const Entry& e : m_list)
    {
        attempt(e.name, "on_join", [&] { e.system->on_join(ctx, player.id); });
    }
}

void SyncSystems::resync(SyncContext& ctx, core::PlayerId player, std::uint8_t parts)
{
    namespace part = core::digest_part;
    if (parts & part::k_entities)
    {
        const auto binds = m_entities.snapshot();
        for (const auto& msg : binds)
        {
            m_out.to_player(player, msg);
        }
        m_out.to_player(player, core::EntitiesSyncedMsg{static_cast<std::uint32_t>(binds.size())});
    }
    const std::pair<std::uint8_t, SyncSystem*> systems[] = {{part::k_money, &m_money},
                                                            {part::k_time, &m_clock},
                                                            {part::k_shelves, &m_shelves},
                                                            {part::k_warehouse, &m_warehouse},
                                                            {part::k_tank, &m_fuel_tank}};
    for (const auto& [bit, system] : systems)
    {
        if (parts & bit)
        {
            attempt(system_name(*system), "resync", [&] { system->on_join(ctx, player); });
        }
    }
}

void SyncSystems::left(SyncContext& ctx, const core::ev::RemoteLeft& e)
{
    if (ctx.role == core::Role::Host && e.held)
    {
        log_info("session", std::format("player {} ({}) dropped; holding their slot for {:.0f} min", e.id, e.name,
                                        core::k_rejoin_grace / 60));
    }
    else if (ctx.role == core::Role::Host && e.timed_out)
    {
        log_warn("session", std::format("player {} stopped responding (game crashed or connection lost)", e.id));
    }
    for (const Entry& entry : m_list)
    {
        attempt(entry.name, "on_left", [&] { entry.system->on_left(ctx, e.id); });
    }
    m_puppets.remove(e.id);
}

void SyncSystems::dump_state(const core::Session* session, double now) const
{
    std::vector<std::string> lines =
        core::entity_lines(m_entities.table(), [this](core::NetId id) { return m_entities.actor(id) != nullptr; });
    for (const Entry& e : m_list)
    {
        if (session)
        {
            e.system->dump_state(lines, now);
        }
        if (e.off || e.update_faults.total() + e.tick_faults.total() > 0)
        {
            lines.push_back(std::format("{}: {} failed update(s), {} failed tick(s){}", e.name, e.update_faults.total(),
                                        e.tick_faults.total(), e.off ? "; switched off" : ""));
        }
    }
    for (const auto& line : m_profile.lines())
    {
        lines.push_back(line);
    }
    for (const auto& line : lines)
    {
        log_info("dump", line);
    }
}

} // namespace gsscoop::game
