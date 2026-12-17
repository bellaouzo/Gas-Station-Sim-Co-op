#include "QueueNotifications.h"

#include "CustomerShare.h"
#include "game/engine/ActorRead.h"
#include "game/engine/CachedObject.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/maintenance/CarWashParts.h"
#include "game/maintenance/GarageParts.h"
#include "game/ui/hud/SideNotifications.h"

#include <format>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// GSS_NotificationManager_WBP_C's lines
const Prop<std::int32_t> k_line_amount{L"Amount"};

const char* line_name(std::uint8_t type)
{
    switch (type)
    {
    case notice::k_register:
        return "for the register";
    case notice::k_fuel:
        return "for fuel";
    case notice::k_car_wash:
        return "for the car wash";
    case notice::k_garage:
        return "for the garage";
    default:
        return "";
    }
}

// The service lines change when a car arrives or leaves, so each one is logged; the queues only once.
bool log_every_change(std::uint8_t type)
{
    return type == notice::k_car_wash || type == notice::k_garage;
}

} // namespace

QueueNotifications::QueueNotifications(const platform::Config& config, const CustomerShare& customers)
    : m_config(config), m_customers(customers), m_lifts{L"CarLift", &lift_car},
      m_stations{L"CarWashStation", &station_car}
{
}

std::vector<UObject*> QueueNotifications::Holders::live(double now)
{
    if (search.due(now))
    {
        std::vector<UObject*> all;
        find_all_of(class_name, all);
        found.clear();
        for (UObject* obj : all)
        {
            if (live_actor(obj))
            {
                found.emplace_back(obj);
            }
        }
    }
    std::vector<UObject*> out;
    for (const auto& weak : found)
    {
        if (UObject* obj = weak.Get(); obj && live_actor(obj))
        {
            out.push_back(obj);
        }
    }
    return out;
}

void QueueNotifications::stop()
{
    m_running = false;
    m_manager.reset();
    m_tick.reset();
    m_counted = k_never;
    m_set.clear();
    m_stuck.clear();
    m_moved.clear();
    for (Holders* h : {&m_lifts, &m_stations})
    {
        h->found.clear();
        h->search.reset();
    }
}

UObject* QueueNotifications::manager(double now)
{
    return m_manager.get(now, [] { return notice::find_manager(); });
}

void QueueNotifications::tick(SyncContext& ctx)
{
    // A client's checkout of a host customer never reaches the host's own count, so the host's lines are set too.
    const bool host_counts = ctx.role == core::Role::Host && m_config.share_customers && m_config.serve_host_customers;
    const bool client_counts = ctx.role == core::Role::Client && m_customers.showing_replicas();
    if (host_counts || client_counts)
    {
        count(m_customers.tasks(), ctx.now, client_counts);
    }
}

void QueueNotifications::count(const core::CustomerTasks& tasks, double now, bool services)
{
    const bool changed = tasks.revision() != m_counted;
    if (!changed && !m_tick.due(now))
    {
        return;
    }
    if (changed)
    {
        m_tick.wait(now);
    }
    m_counted = tasks.revision();
    if (UObject* m = manager(now))
    {
        show(m, notice::k_register, static_cast<std::int32_t>(tasks.count_arrived(core::CustomerStage::Paying)));
        show(m, notice::k_fuel, static_cast<std::int32_t>(tasks.count_arrived(core::CustomerStage::Fueling)));
        // The host's own GoToCarWash and GoToCarRepair tasks make these lines there; the copies here run no tasks.
        // The host's game adds its line when the car is put on a lift or in a wash station (StartTask, PutInCar),
        // not while the car drives in. The lifts and stations here are given the host's cars.
        if (services)
        {
            show(m, notice::k_car_wash, parked(tasks, "GoToCarWash_C", m_stations, now));
            show(m, notice::k_garage, parked(tasks, "GoToCarRepair_C", m_lifts, now));
        }
    }
}

std::int32_t QueueNotifications::parked(const core::CustomerTasks& tasks, std::string_view task, Holders& holders,
                                        double now) const
{
    const auto ids = tasks.with_task(task);
    if (ids.empty())
    {
        return 0;
    }
    std::set<UObject*> cars;
    for (UObject* holder : holders.live(now))
    {
        if (UObject* car = holders.car(holder))
        {
            cars.insert(car);
        }
    }
    std::int32_t n = 0;
    for (const core::NetId id : ids)
    {
        if (UObject* car = m_customers.replica_car(id); car && cars.contains(car))
        {
            ++n;
        }
    }
    return n;
}

void QueueNotifications::show(UObject* manager, std::uint8_t type, std::int32_t amount)
{
    const auto lines = notice::find_lines(manager, type);
    for (std::size_t i = 1; i < lines.size(); ++i)
    {
        notice::remove(manager, lines[i]);
    }
    if (lines.size() > 1)
    {
        log_info("customers",
                 std::format("removed {} extra HUD notification line(s) {}", lines.size() - 1, line_name(type)));
    }
    UObject* line = lines.empty() ? nullptr : lines.front();
    const bool chatty = log_every_change(type);
    if (!line)
    {
        // the amount is set on the next tick
        m_set.erase(type);
        if (amount > 0 && notice::create(manager, type) && (m_logged.insert(type).second || chatty))
        {
            log_info("customers",
                     std::format("HUD notification {} shown for the host's customers ({})", line_name(type), amount));
        }
        return;
    }
    if (amount <= 0)
    {
        notice::remove(manager, line);
        m_set.erase(type);
        if (chatty)
        {
            log_info("customers",
                     std::format("HUD notification {} removed (no host customers there)", line_name(type)));
        }
        return;
    }
    const auto current = k_line_amount.get(line);
    if (!current || *current == amount)
    {
        return;
    }
    // The native call sets Amount (adds to it when Condition is true) and redraws the "xN" text.
    // Writing Amount and calling OnUpdateNotification left the old text on screen.
    FunctionCall update(line, STR("UpdateNotification"));
    if (!update.set<std::int32_t>("InAmount", amount) || !update.set<bool>("Condition", false) || !update.invoke())
    {
        return;
    }
    if (const auto after = k_line_amount.get(line); after != amount)
    {
        if (m_stuck.insert(type).second)
        {
            log_warn("customers", std::format("HUD notification {} reads {} right after it was set to {}; logged once",
                                              line_name(type), after.value_or(-1), amount));
        }
        return;
    }
    // The host's game adds or takes one as its own customers come and go.
    const auto last = m_set.find(type);
    if (last != m_set.end() && last->second != *current && m_moved.insert(type).second)
    {
        log_info("customers",
                 std::format("the game changed the HUD notification {} from {} to {}; set to {}, logged once",
                             line_name(type), last->second, *current, amount));
    }
    m_set[type] = amount;
    if (m_logged.insert(type).second || chatty)
    {
        log_info("customers",
                 std::format("HUD notification {} now counts the host's customers ({})", line_name(type), amount));
    }
}

} // namespace gsscoop::game
