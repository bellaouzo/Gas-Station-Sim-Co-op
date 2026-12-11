#include "FuelOrderForward.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/HookRegistry.h"
#include "game/engine/Log.h"
#include "game/engine/ReplicaSpawn.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>
#include <Unreal/UObject.hpp>
#include <utility>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "fuel";
constexpr const char* k_order = "/Script/GSS2.PC_FuelOrder:TryOrderFuel";
constexpr std::uint8_t k_gas_station = 0; // EFuelMagazine::GAS_STATION
constexpr double k_watch_time = 30.0;
// a tanker spawns a few seconds after the order (fuel.md) and takes the pending fuel then
constexpr double k_hold_time = 90.0;
constexpr double k_retry_time = 5.0;
constexpr float k_epsilon = 0.01f;

std::optional<float> read_pending(UObject* pending)
{
    const auto* level =
        pending ? pending->GetValuePtrByPropertyNameInChain<float>(STR("CurrentFuelCapacity")) : nullptr;
    return level ? std::optional<float>(*level) : std::nullopt;
}

// Through AddFuel, so the PC's fuel line updates. AddFuel may keep the pending fuel under a capacity
// meant for tanks; then the field is written directly.
std::optional<float> change_pending(UObject* pending, float delta)
{
    const auto before = read_pending(pending);
    if (!before)
    {
        return std::nullopt;
    }
    const float target = std::max(*before + delta, 0.f);
    FunctionCall call(pending, STR("AddFuel"));
    if (call.valid() && call.set<float>("Amount", delta))
    {
        call.invoke();
    }
    auto* field = pending->GetValuePtrByPropertyNameInChain<float>(STR("CurrentFuelCapacity"));
    if (std::fabs(*field - target) >= k_epsilon)
    {
        log_warn(k_system,
                 std::format("AddFuel left the pending fuel at {:.1f} L instead of {:.1f} L; written directly", *field,
                             target));
        *field = target;
    }
    return *field;
}

template <class T> std::optional<T> widget_field(UObject* widget, const wchar_t* name)
{
    const auto* p = widget ? widget->GetValuePtrByPropertyNameInChain<T>(name) : nullptr;
    return p ? std::optional<T>(*p) : std::nullopt;
}

} // namespace

void FuelOrderForward::install(HookRegistry& hooks)
{
    hooks.block(k_order, k_system, [this](HookCall& call) {
        if (m_running && m_role == core::Role::Client && m_suppressed)
        {
            on_order(call.self());
        }
        else if (m_running && m_role == core::Role::Host)
        {
            m_probe.before(m_singletons.find(L"GSSGameState", m_now), m_now, "TryOrderFuel");
        }
        return false;
    });
    hooks.post(k_order, k_system, [this](HookCall&) {
        if (m_running && m_role == core::Role::Host)
        {
            m_probe.after();
        }
    });
}

void FuelOrderForward::routes(SyncRouter& router)
{
    router.on<core::FuelOrderMsg>([this](SyncContext& ctx, core::PlayerId from, const core::FuelOrderMsg& m) {
        if (m_running && m_role == core::Role::Host)
        {
            on_forwarded(ctx, from, m);
        }
    });
}

void FuelOrderForward::start(SyncContext& ctx)
{
    stop();
    m_role = ctx.role;
    m_suppressed = ctx.suppressed;
    m_now = ctx.now;
    m_running = true;
}

void FuelOrderForward::stop()
{
    m_running = false;
    m_singletons.clear();
    m_tank.forget();
    m_tanker.clear();
    m_probe.clear();
    m_held.clear();
    m_baseline.reset();
    m_watching = false;
    m_forwarded = false;
    m_told_waiting = false;
    m_check.reset();
}

std::string FuelOrderForward::dump() const
{
    return m_held.size() ? std::format("{} client fuel orders ({:.1f} L) still wait in the pending fuel for a tanker",
                                       m_held.size(), m_held.total())
                         : std::string();
}

UObject* FuelOrderForward::pending_fuel(double now)
{
    return field_object(m_singletons.find(L"GSSGameState", now), STR("ProductsInventory"));
}

void FuelOrderForward::tick(SyncContext& ctx)
{
    m_now = ctx.now;
    if (m_running && m_role == core::Role::Host)
    {
        m_probe.tick(ctx.now);
    }
    if (!m_running || m_check.waiting(ctx.now))
    {
        return;
    }
    m_check.wait(ctx.now);
    if (m_role == core::Role::Host)
    {
        follow_pending(ctx);
    }
    else if (m_watching)
    {
        watch(ctx);
    }
}

void FuelOrderForward::on_order(UObject* widget)
{
    const auto magazine = widget_field<std::uint8_t>(widget, STR("MagazineType"));
    const float amount = widget_field<float>(widget, STR("AmountToOrder")).value_or(0.f);
    if (magazine && *magazine != k_gas_station)
    {
        log_info(k_system, std::format("client fuel order: {:.0f} L for the airport, left to this game", amount));
        return;
    }
    if (!m_watching)
    {
        m_baseline = read_pending(pending_fuel(m_now));
    }
    m_watching = true;
    m_forwarded = false;
    m_watch_until = m_now + k_watch_time;
    log_info(k_system, std::format("client fuel order: {:.0f} L; pending fuel before it: {}", amount,
                                   m_baseline ? std::format("{:.1f} L", *m_baseline)
                                              : std::string("unreadable (ProductsInventory not found)")));
}

void FuelOrderForward::watch(SyncContext& ctx)
{
    UObject* pending = pending_fuel(ctx.now);
    const auto now_pending = read_pending(pending);
    if (now_pending && !m_baseline)
    {
        m_baseline = now_pending;
    }
    if (const float gain = now_pending ? core::fuel_gained(*m_baseline, *now_pending) : 0.f; gain > 0.f)
    {
        const float left = change_pending(pending, -gain).value_or(*now_pending);
        const float taken = *now_pending - left;
        m_baseline = left;
        if (taken >= k_epsilon)
        {
            m_forwarded = true;
            ctx.out.to_host(core::FuelOrderMsg{k_gas_station, taken});
            log_info(k_system, std::format("client fuel order: {:.1f} L taken out of this game's pending fuel and "
                                           "sent to the host",
                                           taken));
        }
        else
        {
            log_error(k_system, std::format("client fuel order: couldn't take {:.1f} L out of this game's pending "
                                            "fuel; it stays here and no tanker brings it",
                                            gain));
        }
    }
    if (ctx.now >= m_watch_until)
    {
        m_watching = false;
        m_baseline.reset();
        if (!m_forwarded)
        {
            log_warn(k_system, "client fuel order: nothing reached this game's pending fuel (ProductsInventory) "
                               "within 30 s; the order was refused, or the fuel goes somewhere else");
        }
    }
}

void FuelOrderForward::on_forwarded(SyncContext& ctx, core::PlayerId from, const core::FuelOrderMsg& m)
{
    if (m.magazine != k_gas_station)
    {
        log_warn(k_system, std::format("player {} sent a fuel order for magazine {}; only the gas station is shared",
                                       from, m.magazine));
        return;
    }
    follow_pending(ctx);
    UObject* pending = pending_fuel(ctx.now);
    const auto before = read_pending(pending);
    const auto after = before ? change_pending(pending, m.litres) : std::nullopt;
    const float added = after ? std::max(*after - *before, 0.f) : 0.f;
    if (after)
    {
        m_held.set_known(*after);
        m_held.add(from, added, ctx.now + k_hold_time);
        m_tanker.want();
        log_info(k_system, std::format("player {} ordered {:.1f} L of fuel: added to the pending fuel ({:.1f} L "
                                       "now) for the next tanker; into the tank in {:.0f} s if no tanker takes it",
                                       from, added, *after, k_hold_time));
    }
    if (const float rest = m.litres - added; rest >= k_epsilon)
    {
        log_warn(k_system, std::format("player {} ordered {:.1f} L of fuel: no pending fuel to add {:.1f} L to here; "
                                       "pouring it straight into the tank",
                                       from, m.litres, rest));
        if (!pour(from, rest, nullptr, ctx.now))
        {
            log_error(k_system, std::format("player {}'s fuel order: {:.1f} L lost", from, rest));
        }
    }
}

void FuelOrderForward::follow_pending(SyncContext& ctx)
{
    m_tanker.tick(m_singletons.find(L"GSSGameState", ctx.now), ctx.now);
    UObject* pending = pending_fuel(ctx.now);
    const auto level = read_pending(pending);
    if (!level)
    {
        return;
    }
    for (const auto& part : m_held.observe(*level))
    {
        log_info(k_system,
                 std::format("player {}'s fuel order: {:.1f} L left with a tanker", part.player, part.litres));
    }
    if (m_held.any_due(ctx.now) && m_tanker.worth_waiting(ctx.now))
    {
        if (!std::exchange(m_told_waiting, true))
        {
            log_info(k_system,
                     std::format("client fuel orders ({:.1f} L) are due, but {}; waiting for it up to "
                                 "{:.0f} s before pouring them into the tank",
                                 m_held.total(), m_tanker.status(ctx.now), core::VehicleCall::k_queue_patience));
        }
        return;
    }
    m_told_waiting = false;
    bool poured = false;
    for (const auto& order : m_held.take_due(ctx.now, *level))
    {
        log_warn(k_system,
                 std::format("player {}'s fuel order: {:.1f} L still pending after {:.0f} s: {}", order.player,
                             order.litres, ctx.now - order.due + k_hold_time, m_tanker.status(ctx.now)));
        poured = true;
        if (!pour(order.player, order.litres, pending, ctx.now))
        {
            m_held.add(order.player, order.litres, ctx.now + k_retry_time);
        }
    }
    if (const auto now_pending = read_pending(pending))
    {
        m_held.set_known(*now_pending);
        if (poured && *now_pending < k_epsilon)
        {
            m_tanker.cancel(m_singletons.find(L"GSSGameState", ctx.now));
        }
    }
}

// Into the tank only as far as it has room. What is left stays pending for the next tanker.
std::optional<float> FuelOrderForward::pour(core::PlayerId player, float litres, UObject* pending, double now)
{
    const auto tank = m_tank.read(now);
    if (!tank)
    {
        log_warn(k_system, std::format("player {}'s fuel order: the tank can't be read; trying again in {:.0f} s",
                                       player, k_retry_time));
        return std::nullopt;
    }
    const float room = tank->capacity > 0.f ? std::max(tank->capacity - tank->level, 0.f) : litres;
    const float amount = std::min(litres, room);
    float poured = 0.f;
    if (amount >= k_epsilon && m_tank.add(amount, now))
    {
        poured = std::max(m_tank.read(now).value_or(*tank).level - tank->level, 0.f);
    }
    if (pending && poured >= k_epsilon)
    {
        change_pending(pending, -poured);
    }
    log_info(k_system, std::format("player {}'s fuel order: {:.1f} L poured straight into the tank ({:.1f} of "
                                   "{:.0f} L)",
                                   player, poured, tank->level + poured, tank->capacity));
    if (const float rest = litres - poured; rest >= k_epsilon)
    {
        log_warn(k_system,
                 std::format("player {}'s fuel order: {:.1f} L didn't fit into the tank; {}", player, rest,
                             pending ? "they stay in the pending fuel for the next tanker" : "they are lost"));
    }
    return poured;
}

} // namespace gsscoop::game
