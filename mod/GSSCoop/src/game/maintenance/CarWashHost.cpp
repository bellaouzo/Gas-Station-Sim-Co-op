// The host side of CarWashShare: the pump pressure and the wash stations it sends, and a client's pump
// use, washing progress and finished cars applied to the host's game.
#include "CarWashParts.h"
#include "CarWashShare.h"
#include "core/protocol/CarWashMessages.h"
#include "core/ScopedSet.h"
#include "game/customers/CustomerShare.h"
#include "game/economy/StatCredit.h"
#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"

#include <algorithm>
#include <format>
#include <string>
#include <Unreal/UObject.hpp>
#include <utility>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "carwash";
constexpr auto k_cat = core::LogCat::Maintenance;

using Cars = std::vector<std::pair<core::NetId, UObject*>>;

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
