#include "QueueNotifications.h"

#include "CustomerShare.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/RawTypes.h"

#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

#include <format>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr double k_interval = 0.5;
constexpr double k_search_interval = 2.0;
// ENotificationType and ESpecialCharacterType::DEFAULT
constexpr std::uint8_t k_register = 8;
constexpr std::uint8_t k_fuel = 9;
constexpr std::uint8_t k_default_character = 0;

template <class T> T* field(UObject* obj, const wchar_t* name)
{
    return obj ? obj->GetValuePtrByPropertyNameInChain<T>(name) : nullptr;
}

// The manager's side notification for this type, for ordinary (not VIP) customers.
UObject* find_line(UObject* manager, std::uint8_t type)
{
    const auto* lines = field<RawArray>(manager, STR("Notifications"));
    for (std::int32_t i = 0; lines && lines->data && i < lines->num; ++i)
    {
        UObject* line = reinterpret_cast<UObject* const*>(lines->data)[i];
        const auto* t = field<std::uint8_t>(line, STR("NotificationType"));
        const auto* c = field<std::uint8_t>(line, STR("SpecialCharacterType"));
        if (t && c && *t == type && *c == k_default_character && !line->IsUnreachable())
        {
            return line;
        }
    }
    return nullptr;
}

} // namespace

void QueueNotifications::stop()
{
    m_running = false;
    m_manager = FWeakObjectPtr();
    m_next_tick = 0.0;
    m_next_search = 0.0;
}

UObject* QueueNotifications::manager(double now)
{
    if (UObject* cached = m_manager.Get())
    {
        return cached;
    }
    if (now < m_next_search)
    {
        return nullptr;
    }
    m_next_search = now + k_search_interval;
    std::vector<UObject*> found;
    UObjectGlobals::FindAllOf(STR("GSS_NotificationManager_WBP_C"), found);
    for (UObject* obj : found)
    {
        if (obj && !obj->IsUnreachable() && !obj->HasAnyFlags(RF_ClassDefaultObject))
        {
            m_manager = FWeakObjectPtr(obj);
            return obj;
        }
    }
    return nullptr;
}

void QueueNotifications::tick(SyncContext& ctx)
{
    // A client's checkout of a host customer never reaches the host's own count, so the host's lines are set too.
    const bool host_counts =
        ctx.role == core::Role::Host && m_config.share_customers && m_config.serve_host_customers;
    if (host_counts || (ctx.role == core::Role::Client && m_customers.showing_replicas()))
    {
        count(m_customers.tasks(), ctx.now);
    }
}

void QueueNotifications::count(const core::CustomerTasks& tasks, double now)
{
    if (now < m_next_tick)
    {
        return;
    }
    m_next_tick = now + k_interval;
    if (UObject* m = manager(now))
    {
        show(m, k_register, static_cast<std::int32_t>(tasks.count(core::CustomerStage::Paying)));
        show(m, k_fuel, static_cast<std::int32_t>(tasks.count(core::CustomerStage::Fueling)));
    }
}

void QueueNotifications::show(UObject* manager, std::uint8_t type, std::int32_t amount)
{
    UObject* line = find_line(manager, type);
    if (!line)
    {
        if (amount > 0)
        {
            FunctionCall create(manager, STR("CreateNotification"));
            if (create.set<bool>("bShow", true) && create.set<std::uint8_t>("NotificationType", type) &&
                create.set<std::uint8_t>("CharacterType", k_default_character))
            {
                create.invoke();  // the amount is set on the next tick
            }
        }
        return;
    }
    if (amount <= 0)
    {
        FunctionCall remove(manager, STR("RemoveNotification"));
        if (remove.set<UObject*>("Notification", line))
        {
            remove.invoke();
        }
        return;
    }
    const auto* current = field<std::int32_t>(line, STR("Amount"));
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
        log_info("customers", std::format("HUD notification {} now counts the host's customers ({})",
                                          type == k_register ? "for the register" : "for fuel", amount));
    }
}

} // namespace gsscoop::game
