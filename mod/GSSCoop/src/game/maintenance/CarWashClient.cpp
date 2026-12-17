// The client side of CarWashShare: the pump gauge, the host's cars in this world's stations, and asking
// the host to finish a car washed here.
#include "CarWashParts.h"
#include "CarWashShare.h"
#include "core/protocol/ActionMessages.h"
#include "core/protocol/CarWashMessages.h"
#include "core/ScopedSet.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <iterator>
#include <string>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "carwash";
constexpr auto k_cat = core::LogCat::Maintenance;
constexpr float k_station_match = 500.f; // cm between the host's station and this world's
constexpr float k_same_bay = 100.f;

} // namespace

void CarWashShare::client_tick(SyncContext& ctx)
{
    if (UObject* wash = m_wash.get(ctx.now, [] { return first_live_of(L"CarWash"); }))
    {
        client_pressure(ctx, wash);
    }
    const std::vector<UObject*> here = stations(ctx.now);
    for (Bay& bay : m_bays)
    {
        client_bay(ctx, bay, here);
    }
}

void CarWashShare::client_pressure(SyncContext& ctx, UObject* wash)
{
    const auto local = read_pressure(wash);
    const auto used = read_used(wash);
    if (!local || !used)
    {
        return;
    }
    if (*used != 0.f)
    {
        clear_used(wash);
    }
    if (m_sync.host_pressure())
    {
        if (const auto u = m_sync.used(*used, ctx.now))
        {
            const float drop = m_last_gauge ? std::max(*m_last_gauge - local->pressure, 0.f) : 0.f;
            ctx.out.to_host(core::CarWashUsedMsg{*u, drop});
            ++m_used;
            trace(k_cat, k_system, "washing here used {:.2f} of pump pressure; sent to the host", *u);
        }
    }
    m_last_gauge = local->pressure;
    const auto host = m_sync.due(*local, ctx.now, k_hold);
    if (!host)
    {
        return;
    }
    core::ScopedSet applying(m_applying, true);
    const bool ok = apply_pressure(wash, *host);
    applying.restore();
    m_last_gauge = read_pressure(wash).value_or(*host).pressure;
    ++m_applied;
    if (!ok)
    {
        log_warn(k_system, "couldn't set the pump pressure to the host's");
    }
    else if (m_applied == 1)
    {
        log_info(k_system, std::format("pump set to the host's {:.2f} of {:.2f} (was {:.2f})", host->pressure,
                                       host->max, local->pressure));
    }
    else
    {
        trace(k_cat, k_system, "pump set to the host's {:.2f} (was {:.2f})", host->pressure, local->pressure);
    }
}

void CarWashShare::client_bay(SyncContext& ctx, Bay& bay, const std::vector<UObject*>& here)
{
    UObject* station = bay.station.Get();
    if (!station || !live_actor(station))
    {
        station = nullptr;
        float best = k_station_match * k_station_match;
        for (UObject* obj : here)
        {
            if (const float d = core::squared_distance(actor_location(obj), bay.pos); d <= best)
            {
                station = obj;
                best = d;
            }
        }
        bay.station = station ? FWeakObjectPtr(station) : FWeakObjectPtr();
    }
    if (!station)
    {
        return;
    }
    const core::WashBay& host = bay.host;
    UObject* replica = host.vehicle != core::k_no_entity ? m_customers.replica_vehicle(host.vehicle) : nullptr;
    const bool done = (host.flags & core::k_wash_done) != 0;
    UObject* car = done ? nullptr : replica;
    // Lets this world's pistol wash the replica (hypothesis); no game logic runs for it.
    if (station_car(station) != car && set_station_car(station, car))
    {
        const core::NetId now_in = car ? host.vehicle : core::k_no_entity;
        if (now_in != bay.written)
        {
            log_info(k_system, car ? std::format("host car {} is in {} here", host.vehicle, narrow(station->GetName()))
                                   : std::format("{} is empty here", narrow(station->GetName())));
        }
        bay.written = now_in;
        if (!car)
        {
            clear_pistol_shine(station_pistol(station));
        }
    }
    if (car && station_car(station) == car)
    {
        client_start(bay, station, car);
    }
    // The pistol here is only ever in this player's hands. While it is, this player's washing leads and the
    // host's progress is only the echo of it.
    const bool washing_here = pistol_held(station_pistol(station));
    if (replica && (done || !washing_here))
    {
        client_paint(bay, replica, done);
    }
    if (m_sync.start_machine(host))
    {
        const bool ok = start_machine(station);
        log_info(k_system, std::format("host car {} is in the automatic wash; {}", host.vehicle,
                                       ok ? "started the machine here" : "couldn't start the machine here"));
    }
    if (!car || (host.flags & core::k_wash_automatic) != 0)
    {
        return;
    }
    // The game here measures every 3 s at best while this player holds the pistol; measure_tick measures
    // sooner where the spray landed. Without the brush hook the spray isn't seen, so holding the pistol counts.
    if (washing_here && !m_brush_hooked)
    {
        m_measure.stroked(host.vehicle, ctx.now);
    }
    const auto p = wash_progress(car);
    if (!p)
    {
        return;
    }
    const std::uint8_t pct = p->percent;
    const auto send = washing_here ? m_sync.progress_to_send(host, pct) : std::nullopt;
    if (send)
    {
        ctx.out.to_host(core::CarWashProgressMsg{host.vehicle, *send});
    }
    if (bay.progress_logged != host.vehicle ||
        std::abs(int{pct} - bay.logged_pct) >= core::CarWashSync::k_progress_step)
    {
        bay.progress_logged = host.vehicle;
        bay.logged_pct = pct;
        log_info(k_system,
                 std::format("host car {} here: {}% ({:.2f} of its dirt left, target {:.2f}), host {}%, pistol {}{}",
                             host.vehicle, pct, p->dirt / p->start, p->target, host.progress,
                             washing_here ? "in hand" : "not in hand", send ? "; sent to the host" : ""));
    }
    if (m_sync.report_clean(host, pct))
    {
        ask_done(ctx, host.vehicle,
                 std::format("{:.2f} dirt left, target {:.2f}", p->dirt / p->start, p->target).c_str());
    }
}

// The host's car got its dirt setup from PutInCar, which the replica never ran (hypothesis), so the
// station is asked to set up its hand wash and the pistol is pointed back at the station.
void CarWashShare::client_start(Bay& bay, UObject* station, UObject* car)
{
    if (!m_sync.start_hand_wash(bay.host))
    {
        return;
    }
    const std::string before = wash_setup_text(station, car);
    const bool relinked = relink_pistol(station);
    core::ScopedSet painting(m_painting, true);
    // The washing material is made from the wash mesh look, which the replica rolled itself.
    const bool look = bay.host.look && set_wash_look(car, *bay.host.look);
    const bool put = put_in_car(station, car);
    // PutInCar snaps the car onto the bay's spot, which the host's car may not have reached here yet.
    m_customers.put_back_car(bay.host.vehicle);
    painting.restore();
    const bool ok = start_hand_wash(station);
    prime_wash_mesh(car);
    log_info(k_system,
             std::format("host car {} is in a hand wash; setup before: {}; pistol relinked {}; PutInCar {}; "
                         "StartNonAutomaticWashing {}; look {}; after: {}",
                         bay.host.vehicle, before, relinked ? "yes" : "no", put ? "ok" : "failed", ok ? "ok" : "failed",
                         look ? "the host's" : "its own", wash_setup_text(station, car)));
}

// The host's progress, shown on the replica by the game's own brush call over a grid of the texture. It
// only adds what the local spray did not already clean.
void CarWashShare::client_paint(Bay& bay, UObject* replica, bool done)
{
    if (bay.painted_car != bay.host.vehicle)
    {
        bay.painted_car = bay.host.vehicle;
        bay.painted = 0;
        bay.paint_failures = 0;
    }
    const std::uint8_t want = done ? core::k_wash_full : bay.host.progress;
    if (want <= bay.painted)
    {
        return;
    }
    const auto local = wash_progress(replica);
    // A car the host's spray reaches as strokes already looks like it; the grid would only add blotches.
    if (!done && ((local && local->percent >= want) || m_stroked.contains(bay.host.vehicle)))
    {
        bay.painted = want;
        return;
    }
    // Progress counts against the car's target, so only that share of the texture is painted (all of it once
    // the host is done).
    const float target = local ? local->target : 1.f;
    const auto points = core::wash_strokes(core::texture_percent(bay.painted, target),
                                           done ? core::k_wash_full : core::texture_percent(want, target));
    core::ScopedSet painting(m_painting, true);
    const std::size_t n = paint_clean(replica, points);
    measure_wash(replica);
    painting.restore();
    if (n == points.size())
    {
        log_info(k_system,
                 std::format("car {} painted from {}% to {}% clean like the host's ({} points); progress here {}",
                             bay.host.vehicle, bay.painted, want, n, [&] {
                                 const auto p = wash_progress(replica);
                                 return p ? std::format("{}%", p->percent) : std::string("unreadable");
                             }()));
        bay.painted = want;
    }
    else if (++bay.paint_failures >= 3)
    {
        log_warn(k_system, std::format("couldn't paint car {} clean (ApplyBrushWashes did {} of {} points); giving up",
                                       bay.host.vehicle, n, points.size()));
        bay.painted = want;
    }
}

void CarWashShare::on_shine(UObject* pistol, bool pressed)
{
    UObject* station = pistol ? pistol_station(pistol) : nullptr;
    UObject* car = station ? station_car(station) : nullptr;
    if (!car)
    {
        return;
    }
    const bool ok = shine_car(pistol, car, pressed);
    if (pressed && car != m_shine_logged)
    {
        m_shine_logged = car;
        log_info(k_system, std::format("shift view on the car in {}: {}", narrow(station->GetName()),
                                       ok ? "dirt shown" : "the car has no wash material to show it on"));
    }
}

void CarWashShare::on_car(const core::CarWashCarMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const core::WashBay next{msg.vehicle, msg.flags, msg.progress,
                             core::WashLook{msg.red, msg.green, msg.blue, msg.alpha, msg.coat}};
    auto it = std::find_if(m_bays.begin(), m_bays.end(), [&](const Bay& b) {
        return core::squared_distance(b.pos, msg.station_pos) <= k_same_bay * k_same_bay;
    });
    if (it == m_bays.end())
    {
        m_bays.push_back(Bay{msg.station_pos, {}, {}, core::k_no_entity});
        it = std::prev(m_bays.end());
    }
    const core::WashBay before = it->host;
    it->host = next;
    if (before.vehicle != next.vehicle || before.flags != next.flags)
    {
        log_info(k_system, std::format("host wash station: {}", core::wash_bay_text(next)));
    }
    else
    {
        trace(k_cat, k_system, "host wash station: {}", core::wash_bay_text(next));
    }
    // Right away: the empty bay that follows may arrive before the next poll.
    if (m_sync.leave_washed(next))
    {
        client_done(*it);
    }
    m_poll.reset();
}

// The host's game hid the car's dirt and swapped its wash mesh back for its own meshes; the replica gets the
// same, with the whole texture painted clean too.
void CarWashShare::client_done(Bay& bay)
{
    UObject* replica = m_customers.replica_vehicle(bay.host.vehicle);
    if (!replica || !live_actor(replica))
    {
        log_info(k_system, std::format("the host finished car {}, which has no replica here", bay.host.vehicle));
        return;
    }
    client_paint(bay, replica, true);
    log_info(k_system, std::format("car {} left the wash finished, like the host's: {}", bay.host.vehicle,
                                   show_washed_car(replica)));
}

void CarWashShare::ask_done(SyncContext& ctx, core::NetId vehicle, const char* how)
{
    log_info(k_system, std::format("car {} is washed clean ({}); asking the host to finish it", vehicle, how));
    m_actions.request(ctx, core::k_action_car_wash_done, vehicle, {}, [this, vehicle](const core::ActionOutcome& o) {
        if (!m_running)
        {
            return;
        }
        if (o.status == core::ActionStatus::Accepted)
        {
            log_info(k_system, std::format("the host finished car {}", vehicle));
        }
        else
        {
            log_warn(k_system,
                     std::format("the host did not finish car {} (status {})", vehicle, static_cast<int>(o.status)));
        }
    });
}

} // namespace gsscoop::game
