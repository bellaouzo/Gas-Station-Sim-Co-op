#include "CarWashShare.h"

#include "BrushWashHook.h"
#include "CarWashParts.h"
#include "core/protocol/ActionMessages.h"
#include "core/ScopedSet.h"
#include "game/customers/CustomerShare.h"
#include "game/economy/StatCredit.h"
#include "game/engine/ActorRead.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/PlayerActions.h"

#include <algorithm>
#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "carwash";
constexpr auto k_cat = core::LogCat::Maintenance;
constexpr const char* k_finish = "/Script/GSS2.CarWashStation:FinishCarWashGame";

using Cars = std::vector<std::pair<core::NetId, UObject*>>;

core::NetId id_of(const Cars& cars, UObject* car)
{
    for (const auto& [id, actor] : cars)
    {
        if (actor == car)
        {
            return id;
        }
    }
    return core::k_no_entity;
}

UObject* car_of(const Cars& cars, core::NetId id)
{
    for (const auto& [car_id, actor] : cars)
    {
        if (car_id == id)
        {
            return actor;
        }
    }
    return nullptr;
}

core::CarWashCarMsg to_msg(UObject* station, const core::WashBay& b)
{
    const core::WashLook look = b.look.value_or(core::WashLook{});
    return core::CarWashCarMsg{actor_location(station),
                               b.vehicle,
                               b.flags,
                               b.progress,
                               look.red,
                               look.green,
                               look.blue,
                               look.alpha,
                               look.coat};
}

} // namespace

void CarWashShare::install(HookRegistry& hooks)
{
    // The car reaching its wash target and the automatic machine's end both land here (hypothesis: through
    // their delegates, so the call can be skipped).
    hooks.block(k_finish, k_system, [this](HookCall& call) { return on_finish(call.self()); });
    // The shift view. ShineMaterial finds the car through the station's first queued customer, so on a
    // client, where the car is a replica with no customer, the mod shines the car itself.
    hooks.post("/Script/GSS2.CarWashPistol:ExtraAction", k_system, [this](HookCall& call) {
        if (m_running && m_role == core::Role::Client)
        {
            on_shine(call.self(), call.get<bool>("bPressed").value_or(false));
        }
    });
    m_actions.handle(core::k_action_car_wash_done,
                     [this](core::PlayerId from, core::NetId vehicle, auto) { return on_done(from, vehicle); });
    m_brush_hooked = install_brush_hook();
}

void CarWashShare::detach()
{
    set_brush_watcher({});
}

void CarWashShare::routes(SyncRouter& router)
{
    router.on<core::CarWashStateMsg>([this](SyncContext&, core::PlayerId, const core::CarWashStateMsg& m) {
        if (m_running && m.seq > m_pressure_seen)
        {
            m_pressure_seen = m.seq;
            m_sync.on_host(core::WashPressure{m.pressure, m.max_pressure});
        }
    });
    router.on<core::CarWashUsedMsg>(
        [this](SyncContext&, core::PlayerId from, const core::CarWashUsedMsg& m) { on_used(from, m); });
    router.on<core::CarWashCarMsg>([this](SyncContext&, core::PlayerId, const core::CarWashCarMsg& m) { on_car(m); });
    router.on<core::CarWashProgressMsg>(
        [this](SyncContext&, core::PlayerId from, const core::CarWashProgressMsg& m) { on_progress(from, m); });
    router.on<core::CarWashStrokesMsg>(
        [this](SyncContext& ctx, core::PlayerId from, const core::CarWashStrokesMsg& m) { on_strokes(ctx, from, m); });
}

void CarWashShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = check_car_wash_layout(k_system);
    if (m_running && m_brush_hooked)
    {
        set_brush_watcher([this](UObject* mesh, std::span<const core::WashPoint> points) { on_brush(mesh, points); });
    }
}

void CarWashShare::stop()
{
    for (Bay& bay : m_bays)
    {
        UObject* station = bay.station.Get();
        if (bay.written != core::k_no_entity && station && live_actor(station))
        {
            set_station_car(station, nullptr);
        }
    }
    set_brush_watcher({});
    m_brush_mesh = nullptr;
    m_running = false;
    m_sync.reset();
    m_wash.reset();
    m_stations.clear();
    m_station_search.reset();
    m_poll.reset();
    m_pressure_resend.reset();
    m_pressure_stream.reset();
    m_pressure_seen = 0;
    m_measure.reset();
    m_measure_poll.reset();
    m_stroke_batch.reset();
    m_stroke_out.clear();
    m_stroked.clear();
    m_strokes_sent = 0;
    m_strokes_drawn = 0;
    m_bays.clear();
    m_asks.clear();
    m_host_painted.clear();
    m_done_out.clear();
    m_last_gauge.reset();
    m_applying = false;
    m_painting = false;
    m_shine_logged = nullptr;
    m_announced = false;
    m_fallback_logged = false;
    m_sent = 0;
    m_used = 0;
    m_applied = 0;
    m_finished = 0;
}

std::string CarWashShare::dump() const
{
    return std::format("car wash: {} sent, {} uses, {} applied, {} cars finished, {} strokes sent, {} drawn", m_sent,
                       m_used, m_applied, m_finished, m_strokes_sent, m_strokes_drawn);
}

void CarWashShare::tick(SyncContext& ctx)
{
    if (!m_running || (m_role == core::Role::Client && !ctx.session.active()))
    {
        return;
    }
    if (m_role == core::Role::Client && !m_asks.empty())
    {
        for (const core::NetId vehicle : std::exchange(m_asks, {}))
        {
            for (const Bay& bay : m_bays)
            {
                if (bay.host.vehicle == vehicle && m_sync.report_clean(bay.host, core::k_wash_full))
                {
                    ask_done(ctx, vehicle, "the game here finished it");
                }
            }
        }
    }
    // Ahead of the poll, which may already find the station empty, on the same reliable channel.
    for (const core::CarWashCarMsg& msg : std::exchange(m_done_out, {}))
    {
        ctx.out.broadcast(msg);
        ++m_sent;
    }
    stroke_tick(ctx);
    if (!m_poll.due(ctx.now))
    {
        return;
    }
    if (m_role == core::Role::Host)
    {
        host_tick(ctx);
    }
    else
    {
        client_tick(ctx);
    }
}

std::vector<UObject*> CarWashShare::stations(double now)
{
    if (m_station_search.due(now))
    {
        std::vector<UObject*> found;
        find_all_of(STR("CarWashStation"), found);
        m_stations.clear();
        for (UObject* obj : found)
        {
            if (live_actor(obj))
            {
                m_stations.emplace_back(obj);
            }
        }
    }
    std::vector<UObject*> out;
    for (const auto& weak : m_stations)
    {
        if (UObject* obj = weak.Get(); obj && live_actor(obj))
        {
            out.push_back(obj);
        }
    }
    return out;
}

core::WashBay CarWashShare::read_bay(UObject* station, const Cars& cars)
{
    core::WashBay bay;
    UObject* car = station_car(station);
    bay.vehicle = car ? id_of(cars, car) : core::k_no_entity;
    if (bay.vehicle == core::k_no_entity)
    {
        return bay;
    }
    bay.look = wash_look(car);
    const bool automatic = station_automatic(station);
    bay.flags = static_cast<std::uint8_t>((automatic ? core::k_wash_automatic : 0) |
                                          (m_sync.finished(bay.vehicle) ? core::k_wash_done : 0));
    if (m_sync.finished(bay.vehicle))
    {
        bay.progress = core::k_wash_full;
    }
    else if (const auto p = automatic ? std::nullopt : wash_progress(car))
    {
        bay.progress = p->percent;
    }
    return bay;
}

// Host: the game's own finish counts once per car; a second one (the host's player still washing a car a
// client already finished) is skipped so the car isn't paid twice. Client: always skipped, since the
// payment and the customer belong to the host; the host is asked instead.
bool CarWashShare::on_finish(UObject* station)
{
    if (!m_running || m_applying || !station)
    {
        return false;
    }
    if (m_role == core::Role::Host)
    {
        UObject* car = station_car(station);
        const core::NetId id = id_of(m_customers.host_cars(), car);
        if (id == core::k_no_entity)
        {
            return false;
        }
        if (!m_sync.finish(id))
        {
            log_info(k_system, std::format("car {} was already finished; the game's second finish is skipped", id));
            return true;
        }
        ++m_finished;
        m_poll.reset();
        log_info(k_system, std::format("the host's game finished washing car {}", id));
        queue_done(station, car, id);
        return false;
    }
    if (m_painting)
    {
        return true;
    }
    // A finish before the replica's dirt is gone (the setup call can fire it) must not finish the host's car.
    const auto p = wash_progress(station_car(station));
    if (p && p->percent < core::k_wash_full)
    {
        log_info(
            k_system,
            std::format(
                "the game here finished a car wash with {:.2f} of its dirt left (target {:.2f}); skipped, not asked",
                p->dirt / p->start, p->target));
        return true;
    }
    for (const Bay& bay : m_bays)
    {
        if (bay.station.Get() == station && bay.host.vehicle != core::k_no_entity)
        {
            m_asks.push_back(bay.host.vehicle);
        }
    }
    log_info(k_system, "the game here finished a car wash; skipped, the host finishes it");
    return true;
}

void CarWashShare::host_pressure(SyncContext& ctx, UObject* wash)
{
    const auto p = wash ? read_pressure(wash) : std::nullopt;
    if (!p)
    {
        return;
    }
    const auto msg = [&] {
        return core::CarWashStateMsg{std::max(p->pressure, 0.f), std::max(p->max, 0.f), ++m_pressure_seq};
    };
    // A client that started its car wash sync after the join snapshot would otherwise wait for a change.
    const bool refresh = m_pressure_resend.due(ctx.now);
    if (const auto send = m_sync.pressure_changed(*p))
    {
        ctx.out.broadcast(msg(), m_pressure_stream.changed(ctx.now));
        ++m_sent;
        if (!m_announced)
        {
            m_announced = true;
            log_info(k_system, std::format("the pump is at {:.2f} of {:.2f}; the players get this value",
                                           send->pressure, send->max));
        }
        else
        {
            trace(k_cat, k_system, "sent pump pressure {:.2f} of {:.2f}", send->pressure, send->max);
        }
    }
    else if (m_pressure_stream.settled(ctx.now))
    {
        ctx.out.broadcast(msg());
        ++m_sent;
    }
    else if (refresh)
    {
        ctx.out.broadcast(msg(), core::Channel::Unreliable);
    }
}

void CarWashShare::host_tick(SyncContext& ctx)
{
    host_pressure(ctx, m_wash.get(ctx.now, [] { return first_live_of(L"CarWash"); }));
    const Cars cars = m_customers.host_cars();
    for (UObject* station : stations(ctx.now))
    {
        const auto bay = m_sync.bay_changed(handle_of(station), read_bay(station, cars));
        if (!bay)
        {
            continue;
        }
        ctx.out.broadcast(to_msg(station, *bay));
        ++m_sent;
        const bool step = bay->vehicle != core::k_no_entity && bay->progress > 0 && bay->progress < core::k_wash_full;
        if (step)
        {
            log_info(k_system, std::format("sent {}: {}", narrow(station->GetName()), core::wash_bay_text(*bay)));
        }
        else
        {
            log_info(k_system, std::format("{}: {}{}", narrow(station->GetName()), core::wash_bay_text(*bay),
                                           bay->vehicle != core::k_no_entity
                                               ? "; setup: " + wash_setup_text(station, station_car(station))
                                               : std::string()));
        }
    }
}

void CarWashShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    if (!m_running)
    {
        return;
    }
    UObject* wash = m_wash.get(ctx.now, [] { return first_live_of(L"CarWash"); });
    if (const auto p = wash ? read_pressure(wash) : std::nullopt)
    {
        ctx.out.to_player(id,
                          core::CarWashStateMsg{std::max(p->pressure, 0.f), std::max(p->max, 0.f), ++m_pressure_seq});
    }
    const Cars cars = m_customers.host_cars();
    std::size_t count = 0;
    for (UObject* station : stations(ctx.now))
    {
        ctx.out.to_player(id, to_msg(station, read_bay(station, cars)));
        ++count;
    }
    log_info(k_system, std::format("sent player {} the pump pressure and {} wash station(s)", id, count));
}

// The client already used the pump in its own game. The host runs the same use, so its pressure drops and
// its pump trash comes when the game decides.
void CarWashShare::on_used(core::PlayerId from, const core::CarWashUsedMsg& msg)
{
    UObject* wash = m_running ? m_wash.cached() : nullptr;
    if (!wash)
    {
        return;
    }
    const auto before = read_pressure(wash);
    const auto used_before = read_used(wash);
    bool done = false;
    if (const auto seconds = core::wash_seconds(msg.used, loss_per_second(wash).value_or(0.f)))
    {
        core::ScopedSet applying(m_applying, true);
        const bool called = use_pump(wash, *seconds);
        applying.restore();
        const auto after = read_pressure(wash);
        done = called && ((before && after && !core::same_pressure(*before, *after)) || read_used(wash) != used_before);
    }
    if (!done)
    {
        // CarWashUsageNotification changed nothing: put the client's use in by hand.
        add_used(wash, msg.used);
        if (before)
        {
            apply_pressure(wash, core::WashPressure{std::max(before->pressure - msg.drop, 0.f), before->max});
        }
    }
    if (!m_fallback_logged)
    {
        m_fallback_logged = true;
        log_info(k_system,
                 std::format("player {} used {:.2f} of pump pressure; applied {}", from, msg.used,
                             done ? "through CarWashUsageNotification" : "by hand (the game's use did nothing)"));
    }
    ++m_used;
    m_poll.reset();
    trace(k_cat, k_system, "player {} used {:.2f} of pump pressure, gauge fell {:.2f}", from, msg.used, msg.drop);
}

UObject* CarWashShare::hand_wash_station(UObject* car)
{
    for (const auto& weak : m_stations)
    {
        UObject* obj = weak.Get();
        if (car && obj && live_actor(obj) && station_car(obj) == car && !station_automatic(obj))
        {
            return obj;
        }
    }
    return nullptr;
}

// A client's pistol cleaned part of a host car: the host's car is painted that clean too, the same way a
// client follows the host's progress, but only up to k_host_paint_cap so the finish stays the client's ask.
void CarWashShare::on_progress(core::PlayerId from, const core::CarWashProgressMsg& msg)
{
    if (!m_running || m_role != core::Role::Host || m_sync.finished(msg.vehicle))
    {
        return;
    }
    UObject* car = car_of(m_customers.host_cars(), msg.vehicle);
    if (!hand_wash_station(car))
    {
        log_info(k_system, std::format("player {} washed car {} to {}%, but it is in no hand wash here", from,
                                       msg.vehicle, msg.progress));
        return;
    }
    const auto local = wash_progress(car);
    if (!local)
    {
        log_warn(k_system, std::format("player {} washed car {} to {}%, but its progress here is unreadable", from,
                                       msg.vehicle, msg.progress));
        return;
    }
    const std::uint8_t want = std::min(msg.progress, k_host_paint_cap);
    std::uint8_t& painted = m_host_painted[msg.vehicle];
    const std::uint8_t here = local->percent;
    if (m_stroked.contains(msg.vehicle))
    {
        return;
    }
    if (want <= painted || here >= want)
    {
        log_info(k_system, std::format("player {} washed car {} to {}%; nothing to paint (painted {}%, {}% here)", from,
                                       msg.vehicle, msg.progress, painted, here));
        painted = std::max(painted, want);
        return;
    }
    const auto points = core::wash_strokes(core::texture_percent(std::max(painted, here), local->target),
                                           core::texture_percent(want, local->target));
    const std::size_t n = paint_clean(car, points);
    // The host's game measures only while its own player holds a pistol, so the share sent to everyone
    // would stand still otherwise.
    measure_wash(car);
    painted = want;
    m_poll.reset();
    if (n != points.size())
    {
        log_warn(k_system, std::format("couldn't paint car {} for player {} (ApplyBrushWashes did {} of {} points)",
                                       msg.vehicle, from, n, points.size()));
        return;
    }
    log_info(k_system, std::format("player {} washed car {} to {}%; painted it here from {}% ({} points)", from,
                                   msg.vehicle, msg.progress, here, n));
}

core::ActionReply CarWashShare::on_done(core::PlayerId from, core::NetId vehicle)
{
    const core::ActionReply denied{core::ActionStatus::Denied, {}, {}};
    if (!m_running)
    {
        return denied;
    }
    if (m_sync.finished(vehicle))
    {
        // The host's game got there first, for instance from the client's progress painted here.
        log_info(k_system, std::format("player {} washed car {} clean; it was already finished", from, vehicle));
        return core::ActionReply{core::ActionStatus::Accepted, {}, {}};
    }
    UObject* car = car_of(m_customers.host_cars(), vehicle);
    UObject* station = hand_wash_station(car);
    if (!station)
    {
        log_info(k_system, std::format("player {} washed car {} clean, but it is in no hand wash here", from, vehicle));
        return denied;
    }
    // The car leaves clean here too, not only as far as the painted progress went.
    if (const auto p = wash_progress(car))
    {
        const auto it = m_host_painted.find(vehicle);
        const std::uint8_t from_pct = it != m_host_painted.end() ? it->second : 0;
        paint_clean(car, core::wash_strokes(core::texture_percent(from_pct, p->target), core::k_wash_full));
    }
    bool ok = false;
    {
        core::ScopedSet applying(m_applying, true);
        // FinishCarWashGame adds CARS_WASHED to the host player's StatKeeper; it belongs to the player who washed.
        StatCreditScope credit(from);
        ok = finish_wash(station);
    }
    if (!ok)
    {
        log_warn(k_system, std::format("couldn't finish car {} for player {}", vehicle, from));
        return denied;
    }
    m_sync.finish(vehicle);
    ++m_finished;
    m_poll.reset();
    log_info(k_system, std::format("player {} washed car {} clean; the host finished it", from, vehicle));
    queue_done(station, car, vehicle);
    return core::ActionReply{core::ActionStatus::Accepted, {}, {}};
}

// The game takes a finished car out of the station in the same frame (GoToCarWash's FinishBeginTask calls
// PutOutCar), so a poll would never see the finish. It goes out on the next tick instead.
void CarWashShare::queue_done(UObject* station, UObject* car, core::NetId vehicle)
{
    const auto flags =
        static_cast<std::uint8_t>((station_automatic(station) ? core::k_wash_automatic : 0) | core::k_wash_done);
    const auto bay = m_sync.bay_changed(
        handle_of(station), core::WashBay{vehicle, flags, core::k_wash_full, car ? wash_look(car) : std::nullopt});
    if (bay)
    {
        m_done_out.push_back(to_msg(station, *bay));
        log_info(k_system, std::format("{}: {}; sent before the game takes the car out", narrow(station->GetName()),
                                       core::wash_bay_text(*bay)));
    }
}

} // namespace gsscoop::game
