#include "OrderProbe.h"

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

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "delivery";
constexpr double k_follow_ups[] = {1.5, 4.0};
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

void OrderProbe::before(UObject* game_state, double now)
{
    if (!game_state)
    {
        return;
    }
    m_state = FWeakObjectPtr(game_state);
    m_started = now;
    ++m_order;
    m_before = take();
    m_follow_ups.clear();
    for (const double after : k_follow_ups)
    {
        m_follow_ups.push_back(now + after);
    }
    log_info(k_system, std::format("order probe {}: {} values read before TryOrderProducts", m_order, m_before.size()));
}

void OrderProbe::after()
{
    if (!m_before.empty())
    {
        log_changes("as TryOrderProducts returned");
    }
}

void OrderProbe::tick(double now)
{
    if (m_follow_ups.empty() || now < m_follow_ups.front())
    {
        return;
    }
    m_follow_ups.erase(m_follow_ups.begin());
    log_changes(std::format("{:.1f} s after the order", now - m_started));
    if (m_follow_ups.empty())
    {
        m_before.clear();
    }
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
