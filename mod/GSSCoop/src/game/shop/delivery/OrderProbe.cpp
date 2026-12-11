#include "OrderProbe.h"

#include "ComingVehicles.h"
#include "game/engine/Log.h"
#include "game/engine/PropertyText.h"
#include "game/engine/ReplicaSpawn.h"

#include <algorithm>
#include <format>
#include <string_view>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/FProperty.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "delivery";
constexpr double k_follow_ups[] = {0.1, 0.5, 1.5, 4.0};
constexpr std::size_t k_max_text = 300;

void add_object(std::map<std::string, std::string>& out, const std::string& label, UObject* obj)
{
    if (!obj)
    {
        return;
    }
    for (UStruct* s = obj->GetClassPrivate(); s; s = s->GetSuperStruct())
    {
        const std::string scope = narrow(s->GetFullName());
        // engine base classes only add noise (tick state, timers, rendering)
        if (scope.find("/Script/Engine.") != std::string::npos ||
            scope.find("/Script/CoreUObject.") != std::string::npos)
        {
            break;
        }
        for (FProperty* p : TFieldRange<FProperty>(s, EFieldIterationFlags::IncludeDeprecated))
        {
            std::string text = export_text(p, p->ContainerPtrToValuePtr<void>(obj), obj);
            if (text.size() > k_max_text)
            {
                text = text.substr(0, k_max_text) + std::format("... ({} chars)", text.size());
            }
            out[label + "." + narrow(p->GetName())] = std::move(text);
        }
    }
}

} // namespace

void OrderProbe::before(UObject* game_state, double now, const char* what)
{
    // Each snapshot exports every property of three objects, which is a visible stutter per order.
    if (!game_state || !log_on(core::LogCat::Delivery))
    {
        return;
    }
    m_state = FWeakObjectPtr(game_state);
    m_started = now;
    m_what = what;
    ++m_order;
    m_before = take();
    m_follow_ups.clear();
    for (const double after : k_follow_ups)
    {
        m_follow_ups.push_back(now + after);
    }
    log_info(k_system, std::format("order probe {}: {} values read before {}", m_order, m_before.size(), m_what));
    m_coming.clear();
    m_to_spawn.clear();
    watch_queues("before " + m_what, true);
}

void OrderProbe::after()
{
    if (!m_before.empty())
    {
        log_changes("as " + m_what + " returned");
        watch_queues("as " + m_what + " returned", true);
    }
}

void OrderProbe::tick(double now)
{
    if (m_follow_ups.empty())
    {
        return;
    }
    const std::string when = std::format("{:.2f} s after the order", now - m_started);
    if (now < m_follow_ups.front())
    {
        watch_queues(when, false);
        return;
    }
    m_follow_ups.erase(m_follow_ups.begin());
    log_changes(when);
    watch_queues(when, true);
    if (m_follow_ups.empty())
    {
        m_before.clear();
    }
}

// Every tick while the probe runs, logged when changed, so an entry added and consumed in between the
// samples still shows.
void OrderProbe::watch_queues(const std::string& when, bool always)
{
    UObject* ai_manager = field_object(m_state.Get(), STR("AIManager"));
    std::string coming = coming_vehicles_text(ai_manager);
    std::string to_spawn = vehicles_to_spawn_text(ai_manager);
    if (always || coming != m_coming || to_spawn != m_to_spawn)
    {
        log_info(k_system, std::format("order probe {}: {} AIManager.ComingVehicles: {}; VehiclesToSpawn: {}", m_order,
                                       when, coming, to_spawn));
    }
    m_coming = std::move(coming);
    m_to_spawn = std::move(to_spawn);
}

void OrderProbe::clear()
{
    m_before.clear();
    m_follow_ups.clear();
    m_state = FWeakObjectPtr();
}

OrderProbe::Snapshot OrderProbe::take() const
{
    Snapshot out;
    UObject* state = m_state.Get();
    if (!state)
    {
        return out;
    }
    add_object(out, "GSSGameState", state);
    add_object(out, "AIManager", field_object(state, STR("AIManager")));
    add_object(out, "ProductsInventory", field_object(state, STR("ProductsInventory")));
    return out;
}

void OrderProbe::log_changes(const std::string& when) const
{
    const Snapshot now = take();
    int changed = 0;
    for (const auto& [key, value] : now)
    {
        const auto it = m_before.find(key);
        const std::string_view old = it == m_before.end() ? std::string_view("(new)") : std::string_view(it->second);
        if (old != value)
        {
            ++changed;
            log_info(k_system, std::format("order probe {}: {} {} was {}, now {}", m_order, when, key, old, value));
        }
    }
    log_info(k_system, std::format("order probe {}: {} values changed {}", m_order, changed, when));
}

} // namespace gsscoop::game
