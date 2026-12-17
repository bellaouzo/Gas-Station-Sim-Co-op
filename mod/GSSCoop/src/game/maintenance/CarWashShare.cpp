#include "CarWashShare.h"

#include "BrushWashHook.h"
#include "CarWashParts.h"
#include "core/protocol/ActionMessages.h"
#include "core/ScopedSet.h"
#include "game/customers/CustomerShare.h"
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

} // namespace gsscoop::game
