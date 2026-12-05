// The client side of CarWashShare: the pump gauge, the host's cars in this world's stations, and asking
// the host to finish a car washed here.
#include "CarWashParts.h"
#include "CarWashShare.h"
#include "game/customers/CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/Log.h"
#include "game/PlayerActions.h"

#include <algorithm>
#include <format>
#include <iterator>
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
    m_applying = true;
    const bool ok = apply_pressure(wash, *host);
    m_applying = false;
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
    UObject* car = host.vehicle != core::k_no_entity && (host.flags & core::k_wash_done) == 0
                       ? m_customers.replica_vehicle(host.vehicle)
                       : nullptr;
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
    if (const auto p = wash_progress(car); p && m_sync.report_clean(host, p->progress, p->target))
    {
        ask_done(ctx, host.vehicle, std::format("{:.2f} of {:.2f} here", p->progress, p->target).c_str());
    }
}

void CarWashShare::on_car(const core::CarWashCarMsg& msg)
{
    if (!m_running)
    {
        return;
    }
    const core::WashBay next{msg.vehicle, msg.flags, msg.progress};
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
