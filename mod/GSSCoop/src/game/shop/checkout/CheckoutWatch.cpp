#include "CheckoutWatch.h"

#include "game/engine/ActorRead.h"
#include "game/engine/EntityRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"
#include "game/players/PuppetManager.h"

#include <format>
#include <optional>
#include <set>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "watch";
constexpr auto k_cat = core::LogCat::Checkout;
constexpr auto k_fuel_cat = core::LogCat::Fuel;
constexpr float k_worker_spot_max_cm = 400.f; // farther than this from its register, a spot isn't believed

// The host shows the stream itself and passes it on to everyone but the player it came from.
template <class M> void relay(SyncContext& ctx, core::PlayerId from, M msg, core::Channel channel)
{
    if (ctx.role == core::Role::Host)
    {
        msg.sender = from;
        ctx.out.broadcast_except(from, msg, channel);
    }
}

core::Channel fuel_channel(const core::FuelProgressMsg& msg)
{
    return msg.active ? core::Channel::Unreliable : core::Channel::Reliable;
}

} // namespace

void CheckoutWatch::routes(SyncRouter& router)
{
    // On a client, the host relays every player's stream and names the player in it.
    router.on<core::CheckoutEventMsg>([this](SyncContext& ctx, core::PlayerId from, const core::CheckoutEventMsg& m) {
        on_event(ctx, ctx.role == core::Role::Host ? from : m.sender, m);
    });
    router.on<core::CheckoutItemsMsg>([this](SyncContext& ctx, core::PlayerId from, const core::CheckoutItemsMsg& m) {
        on_items(ctx, ctx.role == core::Role::Host ? from : m.sender, m);
    });
    router.on<core::FuelProgressMsg>([this](SyncContext& ctx, core::PlayerId from, const core::FuelProgressMsg& m) {
        on_fuel(ctx, ctx.role == core::Role::Host ? from : m.sender, m);
    });
}

void CheckoutWatch::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_entities = &ctx.entities;
    m_running = true;
    // Only this player's own stream needs the layout; watching works without it.
    m_layout_ok = watch::check_layout();
}

void CheckoutWatch::stop()
{
    m_copies.clear();
    if (m_entities)
    {
        m_motion.stop_all(*m_entities);
    }
    for (const core::PlayerId id : m_facing)
    {
        m_puppets.face(id, std::nullopt);
        m_puppets.stand_at(id, std::nullopt);
    }
    m_facing.clear();
    m_standing.clear();
    m_no_spot.clear();
    m_view.clear();
    m_feed.clear();
    m_fuel_feed.clear();
    m_fills.clear();
    m_out_events.clear();
    m_out_poses.clear();
    m_out_fuel.clear();
    m_belt_read.reset();
    m_fuel_read.reset();
    m_sending = core::k_no_entity;
    m_entities = nullptr;
    m_running = false;
}

std::string CheckoutWatch::station_name(core::NetId id) const
{
    UObject* station = m_entities ? m_entities->actor(id) : nullptr;
    return station ? narrow(station->GetName()) : std::format("station {}", id);
}

void CheckoutWatch::update(UWorld* world, UObject* pawn, double now)
{
    if (!m_running || !m_entities)
    {
        return;
    }
    read_mine(pawn, now);
    for (const auto& [id, belt] : m_view.belts())
    {
        if (now - belt.heard > core::CheckoutView::k_belt_quiet_for)
        {
            log_info(k_system, std::format("nothing heard about player {}'s checkout for a while", id));
        }
    }
    apply(m_view.expire(now));
    run_belts(now);
    m_copies.update(world, now);
    face_stations();
}

void CheckoutWatch::read_mine(UObject* pawn, double now)
{
    if (m_belt_read.due(now))
    {
        m_feed.read(m_layout_ok ? watch::read_register(*m_entities) : std::nullopt, now);
        auto events = m_feed.take_events();
        log_sent(events);
        m_out_events.insert(m_out_events.end(), events.begin(), events.end());
        if (auto poses = m_feed.take_poses())
        {
            m_out_poses.push_back(std::move(*poses));
        }
    }
    if (m_fuel_read.due(now))
    {
        const bool was = m_fuel_feed.active();
        const auto fill = m_layout_ok ? m_fills.read(*m_entities, pawn, now) : std::nullopt;
        if (auto msg = m_fuel_feed.read(fill))
        {
            if (msg->active && !was)
            {
                log_info(k_system, std::format("sharing this fill-up at {} with the other players (target {:.1f} L)",
                                               station_name(msg->station), msg->target));
            }
            else if (!msg->active)
            {
                log_info(k_system,
                         std::format("the fill-up at {} ended at {:.1f} L", station_name(msg->station), msg->litres));
            }
            trace(k_fuel_cat, k_system, "sent fuel {:.2f} of {:.2f} L", msg->litres, msg->target);
            m_out_fuel.push_back(*msg);
        }
    }
}

void CheckoutWatch::log_sent(const std::vector<core::CheckoutEventMsg>& events)
{
    for (const auto& e : events)
    {
        switch (e.step)
        {
        case core::CheckoutStep::Begin:
            if (e.station != m_sending)
            {
                m_sending = e.station;
                log_info(k_system, std::format("sharing this checkout at {} with the other players ({} products)",
                                               station_name(e.station), e.counters.products));
            }
            break;
        case core::CheckoutStep::ItemAdded:
            trace(k_cat, k_system, "sent {} on the belt as slot {}", short_class_name(e.product), e.slot);
            break;
        case core::CheckoutStep::ItemGone:
            trace(k_cat, k_system, "sent slot {} {}", e.slot,
                  e.outcome == core::k_item_failed ? "failed" : "left the counter");
            break;
        case core::CheckoutStep::Counters:
            trace(k_cat, k_system, "sent counters: {}", core::checkout_text(e.counters));
            break;
        case core::CheckoutStep::End:
            log_info(k_system, std::format("the checkout at {} ended: {}", station_name(e.station),
                                           core::checkout_text(e.counters)));
            m_sending = core::k_no_entity;
            break;
        }
    }
}

void CheckoutWatch::tick(SyncContext& ctx)
{
    const core::PlayerId local = ctx.session.local_id();
    if (m_running && local != core::k_no_player)
    {
        const bool host = ctx.role == core::Role::Host;
        const auto send = [&](auto msg, core::Channel channel) {
            msg.sender = local;
            if (host)
            {
                ctx.out.broadcast(msg, channel);
            }
            else
            {
                ctx.out.to_host(msg, channel);
            }
        };
        for (const auto& msg : m_out_events)
        {
            send(msg, core::Channel::Reliable);
        }
        for (const auto& msg : m_out_poses)
        {
            send(msg, core::Channel::Unreliable);
        }
        for (const auto& msg : m_out_fuel)
        {
            send(msg, fuel_channel(msg));
        }
    }
    m_out_events.clear();
    m_out_poses.clear();
    m_out_fuel.clear();
}

void CheckoutWatch::on_event(SyncContext& ctx, core::PlayerId from, const core::CheckoutEventMsg& msg)
{
    if (!m_running || from == core::k_no_player || from == ctx.session.local_id())
    {
        return;
    }
    relay(ctx, from, msg, core::Channel::Reliable);
    const auto* before = m_view.belt(from);
    const core::NetId was = before ? before->station : core::k_no_entity;
    apply(m_view.on_event(from, msg, ctx.now));
    const auto* after = m_view.belt(from);
    if (after && after->station != was)
    {
        log_info(k_system, std::format("player {} started a checkout at {} ({} products)", from,
                                       station_name(after->station), after->counters.products));
    }
    if (!after && was != core::k_no_entity)
    {
        log_info(k_system, std::format("player {} finished the checkout at {}: {}", from, station_name(was),
                                       core::checkout_text(msg.counters)));
    }
    switch (msg.step)
    {
    case core::CheckoutStep::ItemAdded:
        trace(k_cat, k_system, "player {}: {} on the belt (slot {})", from, short_class_name(msg.product), msg.slot);
        break;
    case core::CheckoutStep::ItemGone:
        trace(k_cat, k_system, "player {}: slot {} {}", from, msg.slot,
              msg.outcome == core::k_item_failed ? "failed" : "left the counter");
        break;
    case core::CheckoutStep::Counters:
        trace(k_cat, k_system, "player {}: {}", from, core::checkout_text(msg.counters));
        break;
    default:
        break;
    }
}

void CheckoutWatch::on_items(SyncContext& ctx, core::PlayerId from, const core::CheckoutItemsMsg& msg)
{
    if (!m_running || from == core::k_no_player || from == ctx.session.local_id())
    {
        return;
    }
    relay(ctx, from, msg, core::Channel::Unreliable);
    for (const auto& pose : m_view.on_items(from, msg, ctx.now))
    {
        m_copies.push(from, pose, msg.seq, msg.time, ctx.now);
    }
}

void CheckoutWatch::on_fuel(SyncContext& ctx, core::PlayerId from, const core::FuelProgressMsg& msg)
{
    if (!m_running || from == core::k_no_player || from == ctx.session.local_id())
    {
        return;
    }
    relay(ctx, from, msg, fuel_channel(msg));
    const bool was = m_view.fill(from) != nullptr;
    if (!m_view.on_fuel(from, msg, ctx.now))
    {
        return;
    }
    if (msg.active && !was)
    {
        log_info(k_system, std::format("player {} is fuelling at {} (target {:.1f} L)", from, station_name(msg.station),
                                       msg.target));
    }
    else if (!msg.active && was)
    {
        log_info(k_system, std::format("player {} stopped fuelling at {}: {:.1f} L", from, station_name(msg.station),
                                       msg.litres));
    }
    trace(k_fuel_cat, k_system, "player {} at {}: {}", from, station_name(msg.station),
          core::fuel_text(msg.litres, msg.target));
}

void CheckoutWatch::on_left(SyncContext&, core::PlayerId id)
{
    apply(m_view.drop_player(id));
    if (m_facing.erase(id) > 0)
    {
        m_puppets.face(id, std::nullopt);
        m_puppets.stand_at(id, std::nullopt);
    }
    m_standing.erase(id);
}

void CheckoutWatch::apply(const std::vector<core::BeltChange>& changes)
{
    for (const auto& change : changes)
    {
        m_copies.apply(change);
    }
}

void CheckoutWatch::face_stations()
{
    std::set<core::PlayerId> facing;
    for (const auto& [id, belt] : m_view.belts())
    {
        if (UObject* station = m_entities->actor(belt.station))
        {
            m_puppets.face(id, actor_location(station));
            stand_behind(id, station, belt.station);
            facing.insert(id);
        }
    }
    for (const auto& [id, fill] : m_view.fills())
    {
        UObject* pump = m_entities->actor(fill.station);
        if (!pump || facing.contains(id))
        {
            continue;
        }
        // While fuelling, the nozzle is in the car's fuel cap, which is what the player looks at.
        UObject* nozzle = field_object(field_object(pump, STR("Pistolet")), STR("ChildActor"));
        m_puppets.face(id, actor_location(live_actor(nozzle) ? nozzle : pump));
        m_puppets.stand_at(id, std::nullopt); // the player is at the pump already
        facing.insert(id);
    }
    for (const core::PlayerId id : m_facing)
    {
        if (!facing.contains(id))
        {
            m_puppets.face(id, std::nullopt);
            m_puppets.stand_at(id, std::nullopt);
            if (m_standing.erase(id) > 0)
            {
                log_verbose(k_system, std::format("player {} back where they stand", id));
            }
        }
    }
    m_facing = std::move(facing);
}

void CheckoutWatch::stand_behind(core::PlayerId id, UObject* station, core::NetId station_id)
{
    // The register minigame leaves the player's body where they clicked from; the cashier's spot reads better.
    auto spot = watch::worker_spot(station);
    if (spot)
    {
        const core::Vec3 at = actor_location(station);
        const float dx = spot->x - at.x, dy = spot->y - at.y;
        if (dx * dx + dy * dy > k_worker_spot_max_cm * k_worker_spot_max_cm)
        {
            spot.reset();
        }
    }
    m_puppets.stand_at(id, spot);
    if (spot && m_standing.insert(id).second)
    {
        log_info(k_system, std::format("player {} stands behind {}", id, station_name(station_id)));
    }
    else if (!spot && m_no_spot.insert(station_id).second)
    {
        log_info(k_system, std::format("{} has no worker spot near it; player {} stays where they are",
                                       station_name(station_id), id));
    }
}

void CheckoutWatch::run_belts(double now)
{
    std::set<core::NetId> wanted;
    if (!m_feed.active()) // the scroll is one value for every register; this player's own belt wins
    {
        for (const auto& [id, belt] : m_view.belts())
        {
            if (belt.counters.belt)
            {
                wanted.insert(belt.station);
            }
        }
    }
    m_motion.sync(wanted, *m_entities, now);
}

void CheckoutWatch::dump_state(std::vector<std::string>& out, double) const
{
    out.push_back(std::format("watch: sending checkout {} ({}), fill-up {}; watching {} checkouts and {} fill-ups, "
                              "{} products shown, {} belts running here",
                              m_feed.active() ? station_name(m_feed.station()) : std::string{"none"},
                              core::checkout_text(m_feed.counters()), m_fuel_feed.active() ? "on" : "off",
                              m_view.belts().size(), m_view.fills().size(), m_copies.size(), m_motion.running()));
    for (const auto& [id, belt] : m_view.belts())
    {
        out.push_back(std::format("watch: player {} at {}: {}, {} products on the counter", id,
                                  station_name(belt.station), core::checkout_text(belt.counters), belt.items.size()));
    }
    for (const auto& [id, fill] : m_view.fills())
    {
        out.push_back(std::format("watch: player {} at {}: {}", id, station_name(fill.station),
                                  core::fuel_text(fill.litres, fill.target)));
    }
}

} // namespace gsscoop::game
