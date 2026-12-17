// The spray itself: what a player's pistol paints into a car's dirt (ApplyBrushWashes, seen through
// BrushWashHook) goes to the other machines, which draw the same points on their copy of the car.
#include "BrushWashHook.h"
#include "CarWashParts.h"
#include "CarWashShare.h"
#include "core/protocol/CarWashMessages.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"

#include <format>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "carwash";

} // namespace

core::NetId CarWashShare::vehicle_of_mesh(UObject* mesh, UObject*& station)
{
    for (UObject* st : stations(m_now))
    {
        UObject* car = station_car(st);
        if (!car || wash_mesh(car) != mesh)
        {
            continue;
        }
        station = st;
        if (m_role == core::Role::Host)
        {
            for (const auto& [id, actor] : m_customers.host_cars())
            {
                if (actor == car)
                {
                    return id;
                }
            }
            return core::k_no_entity;
        }
        for (const Bay& bay : m_bays)
        {
            if (bay.station.Get() == st)
            {
                return bay.host.vehicle;
            }
        }
    }
    return core::k_no_entity;
}

// The game here just painted this player's spray into a car's dirt.
void CarWashShare::on_brush(UObject* mesh, std::span<const core::WashPoint> points)
{
    if (!m_running)
    {
        return;
    }
    if (mesh != m_brush_mesh || m_now - m_brush_at > k_brush_lookup)
    {
        UObject* found = nullptr;
        m_brush_vehicle = vehicle_of_mesh(mesh, found);
        m_brush_station = FWeakObjectPtr(found);
        m_brush_mesh = mesh;
        m_brush_at = m_now;
    }
    UObject* station = m_brush_station.Get();
    const core::NetId vehicle = m_brush_vehicle;
    if (vehicle == core::k_no_entity || !station)
    {
        return;
    }
    if (m_role == core::Role::Client)
    {
        // The host's game measures its own player's washing itself.
        m_measure.stroked(vehicle, m_now);
    }
    const float strength = nozzle_strength(station_pistol(station)).value_or(1.f);
    if (auto closed = m_stroke_batch.add(vehicle, strength, std::vector(points.begin(), points.end()), m_now))
    {
        m_stroke_out.push_back(std::move(*closed));
    }
}

void CarWashShare::stroke_tick(SyncContext& ctx)
{
    m_now = ctx.now;
    if (auto due = m_stroke_batch.due(ctx.now))
    {
        m_stroke_out.push_back(std::move(*due));
    }
    for (core::CarWashStrokesMsg& msg : std::exchange(m_stroke_out, {}))
    {
        if (m_strokes_sent == 0)
        {
            log_info(k_system, std::format("sending this player's spray on car {} ({} strokes in the first batch)",
                                           msg.vehicle, msg.strokes.size()));
        }
        m_strokes_sent += msg.strokes.size();
        if (m_role == core::Role::Host)
        {
            ctx.out.broadcast(std::move(msg));
        }
        else
        {
            ctx.out.to_host(std::move(msg));
        }
    }
    if (m_measure_poll.due(ctx.now))
    {
        measure_tick(ctx.now);
    }
}

// The cars strokes were drawn on, each when core::WashMeasure says its time has come.
void CarWashShare::measure_tick(double now)
{
    for (const core::NetId id : m_measure.waiting())
    {
        UObject* car = nullptr;
        if (m_role == core::Role::Host)
        {
            for (const auto& [car_id, actor] : m_customers.host_cars())
            {
                car = car_id == id ? actor : car;
            }
        }
        else
        {
            car = m_customers.replica_vehicle(id);
        }
        if (!car || !live_actor(car))
        {
            m_measure.forget(id);
            continue;
        }
        const auto progress = wash_progress(car);
        if (m_measure.due(id, progress ? progress->percent : std::uint8_t{0}, now))
        {
            measure_wash(car);
            m_poll.reset();
        }
    }
}

// Another player's spray: drawn on this machine's car, and passed on by the host to the other players.
void CarWashShare::on_strokes(SyncContext& ctx, core::PlayerId from, const core::CarWashStrokesMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    UObject* car = nullptr;
    if (m_role == core::Role::Host)
    {
        for (const auto& [id, actor] : m_customers.host_cars())
        {
            car = id == msg.vehicle ? actor : car;
        }
        ctx.out.broadcast_except(from, msg, core::Channel::Reliable);
    }
    else
    {
        car = m_customers.replica_vehicle(msg.vehicle);
    }
    const std::vector<UObject*> here = stations(ctx.now);
    if (!car || !live_actor(car) || here.empty())
    {
        return;
    }
    const std::size_t n = replay_strokes(car, station_pistol(here.front()), msg.strength, msg.strokes);
    const bool first = m_stroked.insert(msg.vehicle).second;
    m_strokes_drawn += n;
    m_measure.stroked(msg.vehicle, ctx.now);
    if (first || n != msg.strokes.size())
    {
        log_info(k_system, std::format("player {}'s spray on car {}: drew {} of {} strokes here (strength {:.2f})",
                                       from, msg.vehicle, n, msg.strokes.size(), msg.strength));
    }
}

} // namespace gsscoop::game
