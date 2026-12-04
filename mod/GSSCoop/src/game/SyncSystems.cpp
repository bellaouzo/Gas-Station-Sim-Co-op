#include "SyncSystems.h"

#include "core/sync/BuildingSync.h"
#include "core/sync/FuelPriceSync.h"
#include "core/sync/ServeClaims.h"
#include "game/building/Buildings.h"
#include "game/engine/Log.h"

#include <format>
#include <variant>

namespace gsscoop::game
{
namespace
{

constexpr double k_action_timeout = 10.0;

// station actors every later sync system refers to; native class names, subclasses included
constexpr const wchar_t* k_shared_actor_classes[] = {L"Shelf",   L"FuelStation", L"CashShop",
                                                     L"TrashBin", L"CarLift",     L"Computer"};

core::ActionDone serve_done(const core::ServeChange& change)
{
    if (!change.serving)
    {
        return {};
    }
    return [customer = change.customer](const core::ActionOutcome& outcome) {
        if (outcome.status != core::ActionStatus::Accepted)
        {
            log_warn("checkout", std::format("the host did not mark customer {} as served by you (status {}); "
                                             "the host or an employee may take it",
                                             customer, static_cast<int>(outcome.status)));
        }
    };
}

core::ActionDone purchase_done(std::string what, bool close_pc)
{
    return [what = std::move(what), close_pc](const core::ActionOutcome& outcome) {
        if (outcome.status == core::ActionStatus::Accepted)
        {
            log_info("building", std::format("the host applied {}", what));
            if (close_pc && Buildings::close_pc_screen())
            {
                log_info("building", "closed the PC screen so the upgrade shows");
            }
        }
        else
        {
            log_warn("building", std::format("the host did not apply {} (status {}); see the host's log", what,
                                             static_cast<int>(outcome.status)));
        }
    };
}

core::ActionDone fuel_price_done(std::string what, FuelPriceShare& prices)
{
    return [what = std::move(what), &prices](const core::ActionOutcome& outcome) {
        if (outcome.status == core::ActionStatus::Accepted)
        {
            log_info("fuel", std::format("the host set {}", what));
            return;
        }
        log_warn("fuel", std::format("the host did not set {} (status {}); see the host's log", what,
                                     static_cast<int>(outcome.status)));
        prices.on_refused();
    };
}

} // namespace

void SyncSystems::install(HookRegistry& hooks, bool suppress_client_logic)
{
    if (suppress_client_logic)
    {
        m_authority.install(hooks);
    }
    if (m_config.lock_stations)
    {
        m_locks.install(hooks);
    }
    if (m_config.share_items)
    {
        m_items.install(hooks);
    }
    if (m_config.share_customers)
    {
        m_customers.install(hooks);
    }
    if (m_config.share_customers && m_config.serve_host_customers)
    {
        m_checkout.install(hooks);
        m_action_host.on(core::k_action_serve, [this](core::PlayerId from, core::NetId customer, auto args) {
            return m_checkout.on_serve(from, customer, args);
        });
    }
    if (m_config.share_building)
    {
        install_building(hooks);
    }
    m_call_forward.install(hooks, m_config);
    m_fuel_price.install(hooks);
    m_action_host.on(core::k_action_fuel_price, [this](core::PlayerId from, core::NetId, auto args) {
        return m_fuel_price.on_request(from, args);
    });
}

void SyncSystems::install_building(HookRegistry& hooks)
{
    m_building.install(hooks);
    m_action_host.on(core::k_action_upgrade, [this](core::PlayerId from, core::NetId, auto args) {
        return m_building.on_upgrade(from, args);
    });
    m_action_host.on(core::k_action_building_bought, [this](core::PlayerId from, core::NetId building, auto args) {
        return m_building.on_building_bought(from, building, args);
    });
    m_action_host.on(core::k_action_map_bought, [this](core::PlayerId from, core::NetId, auto args) {
        return m_building.on_map_bought(from, args);
    });
    for (const core::ActionId action :
         {core::k_action_upgrade, core::k_action_building_bought, core::k_action_map_bought})
    {
        m_action_client.listen(action, [this](const core::ActionAppliedMsg& a) { m_building.on_applied(a); });
    }
}

void SyncSystems::detach()
{
    m_locks.stop();
    m_checkout.detach();  // leaves the replicas alone
}

void SyncSystems::start(core::Role role, bool suppressed)
{
    m_entities.start(role);
    if (m_config.share_money)
    {
        m_money.start(role);
    }
    if (m_config.sync_time)
    {
        m_clock.start(role);
    }
    if (m_config.share_shelves)
    {
        m_shelves.start(role);
    }
    if (m_config.share_warehouse)
    {
        m_warehouse.start(role);
    }
    if (m_config.lock_stations)
    {
        m_locks.start(role);
    }
    if (m_config.sync_players)
    {
        m_nozzles.start(m_entities, m_locks);
    }
    if (m_config.share_items)
    {
        m_items.start(role, m_entities);
    }
    if (m_config.share_customers)
    {
        // Replicas only replace customers the client no longer spawns itself.
        m_customers.start(role, m_entities, suppressed);
        if (m_config.serve_host_customers)
        {
            m_checkout.start(role, m_entities, m_customers, m_puppets);
        }
    }
    if (m_config.mirror_host_values)
    {
        m_field_mirror.start(role, m_config);
    }
    if (m_config.replay_host_calls)
    {
        m_call_forward.start(role, m_entities);
        m_fuel_price.start(role);  // a client's price reaches the others as the host's forwarded call
    }
    if (m_config.share_building)
    {
        m_building.start(role, m_entities);
    }
    if (role == core::Role::Host)
    {
        for (const auto* cls : k_shared_actor_classes)
        {
            m_entities.track_all_of(cls);
        }
        m_entities.take_outgoing();  // nobody has joined yet; joiners get the snapshot
    }
}

void SyncSystems::stop()
{
    m_checkout.stop();  // first: it takes the replicas out of the register queue
    m_notifications.stop();
    m_puppets.clear();
    m_entities.stop();
    m_money.stop();
    m_clock.stop();
    m_shelves.stop();
    m_warehouse.stop();
    m_locks.stop();
    m_nozzles.stop();
    m_items.stop();
    m_customers.stop();
    m_field_mirror.stop();
    m_call_forward.stop();
    m_building.stop();
    m_fuel_price.stop();
    m_action_client.fail_all();
}

void SyncSystems::update(RC::Unreal::UWorld* world, RC::Unreal::UObject* local_pawn, double now)
{
    m_puppets.update(world, local_pawn, now);
    m_customers.update(world, now);
    m_items.update(world, local_pawn, now);
    m_nozzles.update(local_pawn, now);
}

void SyncSystems::tick(core::Session& session, double now)
{
    m_entities.tick(now);
    for (const auto& msg : m_entities.take_outgoing())
    {
        session.broadcast(msg);
    }
    m_money.tick(session, now);
    m_clock.tick(session, now);
    m_shelves.tick(session, m_entities, now);
    m_warehouse.tick(session, now);
    m_locks.tick(session, m_entities, now);
    m_nozzles.tick(session);
    m_items.tick(session, now);
    m_customers.tick(session, now);
    // A client's checkout of a host customer never reaches the host's own count, so the host's lines are set too.
    const bool host_counts = session.role() == core::Role::Host && m_config.share_customers &&
                             m_config.serve_host_customers;
    if (host_counts || (session.role() == core::Role::Client && m_customers.showing_replicas()))
    {
        m_notifications.tick(m_customers.tasks(), now);
    }
    m_checkout.tick(session, now);
    for (const auto& change : m_checkout.take_serve_changes())
    {
        request_action(&session, core::k_action_serve, change.customer,
                       core::encode_serve({change.station, change.serving}), serve_done(change), now);
    }
    m_field_mirror.tick(session, m_entities, now);
    m_call_forward.tick(session);
    m_building.tick(session, now);
    for (auto& r : m_building.take_requests())
    {
        const bool close_pc = r.action == core::k_action_upgrade;
        request_action(&session, r.action, r.entity, std::move(r.args), purchase_done(std::move(r.what), close_pc),
                       now);
    }
    m_fuel_price.tick(now);
    for (auto& r : m_fuel_price.take_requests())
    {
        request_action(&session, core::k_action_fuel_price, core::k_no_entity, std::move(r.args),
                       fuel_price_done(std::move(r.what), m_fuel_price), now);
    }
    m_action_client.expire(now, k_action_timeout);
}

bool SyncSystems::apply(core::Session& session, const core::SessionEvent& event, double now)
{
    return std::visit([&](const auto& e) { return on(session, e, now); }, event);
}

void SyncSystems::request_action(core::Session* session, core::ActionId action, core::NetId entity,
                                 core::Bytes args, core::ActionDone done, double now)
{
    if (!session || session->role() != core::Role::Client || !session->active())
    {
        if (done)
        {
            done(core::ActionOutcome{0, action, entity, core::ActionStatus::TimedOut, {}});
        }
        return;
    }
    session->send_to_host(m_action_client.request(action, entity, std::move(args), now, std::move(done)));
}

bool SyncSystems::on(core::Session& session, const core::ev::RemoteJoined& e, double now)
{
    m_puppets.add(e.player);
    if (session.role() != core::Role::Host)
    {
        return true;
    }
    for (const auto& msg : m_entities.snapshot())
    {
        session.send_to_player(e.player.id, msg);
    }
    m_money.on_join(session, e.player.id, now);
    m_clock.on_join(session, e.player.id, now);
    m_shelves.on_join(session, m_entities, e.player.id);
    m_warehouse.on_join(session, e.player.id, now);
    m_locks.on_join(session, e.player.id);
    m_items.on_join(session, e.player.id);
    m_customers.on_join(session, e.player.id);
    m_checkout.on_join(session, e.player.id);
    m_field_mirror.on_join(session, e.player.id);
    m_building.on_join(session, e.player.id, now);
    return true;
}

bool SyncSystems::on(core::Session& session, const core::ev::RemoteLeft& e, double now)
{
    m_checkout.on_player_left(e.id);  // before the puppet goes: it is the customer's assistant
    m_puppets.remove(e.id);
    m_nozzles.on_left(e.id, now);
    if (session.role() != core::Role::Host)
    {
        return true;
    }
    if (e.timed_out)
    {
        log_warn("session", std::format("player {} stopped responding (game crashed or connection lost)", e.id));
    }
    m_locks.on_left(session, e.id);
    m_items.on_left(session, e.id, now);
    return true;
}

} // namespace gsscoop::game
