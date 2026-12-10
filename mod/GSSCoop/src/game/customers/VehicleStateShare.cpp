#include "VehicleStateShare.h"

#include "CarControls.h"
#include "core/protocol/CustomerMessages.h"
#include "CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"

#include <format>
#include <set>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "vehicles";
constexpr const char* k_interact_mode = "/Game/Blueprints/Vehicles/00_Vehicle.00_Vehicle_C:VehicleInteractMode";
constexpr const char* k_alarm = "/Game/Blueprints/Vehicles/00_Vehicle.00_Vehicle_C:VehicleAlarm";
// flags for a car CustomerShare hasn't heard of are kept this long, in case they came first
constexpr double k_unknown_grace = 10.0;

// DeliveryShare and TankerHose drive these.
bool own_sync(UObject* car)
{
    return is_a(car, STR("ProductsTruck_BP_C")) || is_a(car, STR("OilTruck_BP_C"));
}

std::string flags_text(std::uint8_t flags)
{
    return std::format("{}, lamps {}, alarm {}, hood {}", flags & core::k_vehicle_parked ? "parked" : "driving",
                       flags & core::k_vehicle_lamps ? "on" : "off", flags & core::k_vehicle_alarm ? "on" : "off",
                       flags & core::k_vehicle_hood_open ? "open" : "closed");
}

} // namespace

void VehicleStateShare::install(HookRegistry& hooks)
{
    // Recorded outside sessions too, so a host that starts one knows the cars already parked.
    hooks.post(k_interact_mode, k_system,
               [this](HookCall& call) { record(m_parked, call.self(), call.get<bool>("bEnable").value_or(false)); });
    hooks.post(k_alarm, k_system,
               [this](HookCall& call) { record(m_alarms, call.self(), call.get<bool>("bEnabled").value_or(false)); });
}

void VehicleStateShare::routes(SyncRouter& router)
{
    router.on<core::VehicleStateMsg>([this](SyncContext&, core::PlayerId, const core::VehicleStateMsg& m) {
        if (m_running)
        {
            m_client.on_msg(m);
            m_dirty = true;
        }
    });
}

bool VehicleStateShare::recording() const
{
    return !m_running || m_role == core::Role::Host;
}

void VehicleStateShare::record(std::map<core::EntityHandle, Seen>& seen, UObject* car, bool on)
{
    if (recording() && car)
    {
        seen[handle_of(car)] = Seen{FWeakObjectPtr(car), on};
        m_dirty = true;
    }
}

void VehicleStateShare::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_running = true;
    m_show = ctx.role == core::Role::Client && ctx.suppressed;
    m_poll.reset();
}

void VehicleStateShare::stop()
{
    m_running = false;
    m_show = false;
    m_dirty = false;
    m_host.clear();
    m_client.clear();
    m_shown.clear();
    m_unknown_since.clear();
}

std::string VehicleStateShare::dump() const
{
    if (m_host.size() == 0 && m_client.size() == 0)
    {
        return {};
    }
    return std::format("vehicle states: {} sent, {} from the host", m_host.size(), m_client.size());
}

void VehicleStateShare::tick(SyncContext& ctx)
{
    m_show = ctx.role == core::Role::Client && ctx.suppressed;
    if (!m_running || (!m_dirty && m_poll.waiting(ctx.now)))
    {
        return;
    }
    m_poll.wait(ctx.now);
    m_dirty = false;
    if (m_role == core::Role::Host)
    {
        poll(ctx);
    }
    else if (m_show && m_customers.showing_replicas())
    {
        apply(ctx.now);
    }
}

void VehicleStateShare::on_join(SyncContext& ctx, core::PlayerId id)
{
    for (const auto& msg : m_host.snapshot())
    {
        ctx.out.to_player(id, msg);
    }
}

void VehicleStateShare::poll(SyncContext& ctx)
{
    std::erase_if(m_parked, [](const auto& e) { return !e.second.car.Get(); });
    std::erase_if(m_alarms, [](const auto& e) { return !e.second.car.Get(); });
    std::set<core::NetId> live;
    for (const auto& [id, car] : m_customers.host_cars())
    {
        if (own_sync(car))
        {
            continue;
        }
        live.insert(id);
        if (auto msg = m_host.observe(id, read(car)))
        {
            trace(core::LogCat::Customers, k_system, "car {}: {}", id, flags_text(msg->flags));
            ctx.out.broadcast(std::move(*msg));
        }
    }
    m_host.keep_only(live);
}

std::uint8_t VehicleStateShare::read(UObject* car) const
{
    const auto seen = [car](const std::map<core::EntityHandle, Seen>& map) -> const Seen* {
        const auto it = map.find(handle_of(car));
        return it != map.end() && it->second.car.Get() == car ? &it->second : nullptr;
    };
    const Seen* parked = seen(m_parked);
    const Seen* alarm = seen(m_alarms);
    return core::vehicle_flags(parked ? parked->on : interact_mode(car).value_or(false), lamps_on(car).value_or(false),
                               alarm && alarm->on, hood_state(car).value_or(core::k_hood_closed));
}

void VehicleStateShare::apply(double now)
{
    for (const core::NetId id : m_client.vehicles())
    {
        if (!m_customers.knows_vehicle(id))
        {
            const double since = m_unknown_since.try_emplace(id, now).first->second;
            if (now - since > k_unknown_grace)
            {
                m_client.forget(id);
                m_shown.erase(id);
                m_unknown_since.erase(id);
            }
            continue;
        }
        m_unknown_since.erase(id);
        UObject* car = m_customers.replica_vehicle(id);
        if (!car)
        {
            continue; // applied once the replica spawns
        }
        if (const auto change = m_client.take(id, key_of(id, car)))
        {
            apply_one(id, car, *change);
        }
    }
}

core::EntityHandle VehicleStateShare::key_of(core::NetId id, UObject* actor)
{
    Shown& shown = m_shown[id];
    if (shown.key == 0 || shown.actor.Get() != actor)
    {
        shown = Shown{FWeakObjectPtr(actor), m_next_key++};
    }
    return shown.key;
}

void VehicleStateShare::apply_one(core::NetId id, UObject* car, const core::VehicleChange& change)
{
    const bool parked = change.flags & core::k_vehicle_parked;
    const bool lamps = change.flags & core::k_vehicle_lamps;
    const bool alarm = change.flags & core::k_vehicle_alarm;
    const bool hood = change.flags & core::k_vehicle_hood_open;
    bool ok = true;
    if ((change.changed & core::k_vehicle_parked) && (!change.fresh || interact_mode(car) != parked))
    {
        ok = park_replica(car, parked) && ok;
    }
    // VehicleInteractMode sets the lamps too, so they are checked after it.
    if (const auto shown = lamps_on(car); shown ? *shown != lamps : (change.changed & core::k_vehicle_lamps) != 0)
    {
        ok = set_lamps(car, lamps) && ok;
    }
    if ((change.changed & core::k_vehicle_alarm) && (!change.fresh || alarm))
    {
        ok = set_alarm(car, alarm) && ok;
    }
    if (change.changed & core::k_vehicle_hood_open)
    {
        const auto state = hood_state(car);
        if (change.fresh && (!state || core::hood_is_open(*state) != hood))
        {
            ok = set_hood(car, hood ? core::k_hood_open : core::k_hood_closed, true) && ok;
        }
        else if (!change.fresh)
        {
            ok = set_hood(car, hood ? core::k_hood_opening : core::k_hood_closing, false) && ok;
        }
    }
    if (!ok)
    {
        log_warn(k_system, std::format("car {}: could not show all of {}", id, flags_text(change.flags)));
    }
    else
    {
        log_info(k_system,
                 std::format("host car {}{}: {}", id, change.fresh ? " shown" : "", flags_text(change.flags)));
    }
}

} // namespace gsscoop::game
