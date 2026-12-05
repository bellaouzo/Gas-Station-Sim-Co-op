#include "QueueNotifications.h"

#include "CustomerShare.h"
#include "game/engine/CachedObject.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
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

} // namespace

void QueueNotifications::stop()
{
    m_running = false;
    m_manager.reset();
    m_tick.reset();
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
    if (!m_tick.due(now))
    {
        return;
    }
    if (UObject* m = manager(now))
    {
        show(m, notice::k_register, static_cast<std::int32_t>(tasks.count(core::CustomerStage::Paying)));
        show(m, notice::k_fuel, static_cast<std::int32_t>(tasks.count(core::CustomerStage::Fueling)));
        // The host's own GoToCarWash and GoToCarRepair tasks make these lines there; the copies here run no tasks.
        if (services)
        {
            show(m, notice::k_car_wash, static_cast<std::int32_t>(tasks.count_task("GoToCarWash_C")));
            show(m, notice::k_garage, static_cast<std::int32_t>(tasks.count_task("GoToCarRepair_C")));
        }
    }
}

void QueueNotifications::show(UObject* manager, std::uint8_t type, std::int32_t amount)
{
    UObject* line = notice::find_line(manager, type);
    if (!line)
    {
        // the amount is set on the next tick
        if (amount > 0 && notice::create(manager, type) && m_logged.insert(type).second)
        {
            log_info("customers",
                     std::format("HUD notification {} shown for the host's customers ({})", line_name(type), amount));
        }
        return;
    }
    if (amount <= 0)
    {
        notice::remove(manager, line);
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
    if (m_logged.insert(type).second)
    {
        log_info("customers",
                 std::format("HUD notification {} now counts the host's customers ({})", line_name(type), amount));
    }
}

} // namespace gsscoop::game
