#include "StationCounters.h"

#include "game/engine/Log.h"
#include "game/engine/Prop.h"

#include <array>
#include <format>
#include <utility>

namespace gsscoop::game
{
namespace
{

// AGSSGameState (GSS2.hpp 0xA44-0xA50, 0xA24)
const Prop<float> k_cash{L"CashMoney"};
const Prop<float> k_fuel_earned{L"FuelEarnedMoney"};
const Prop<float> k_fuel_spent{L"FuelSpendMoney"};
const Prop<float> k_garage{L"GarageMoney"};
const Prop<float> k_throw_record{L"ThrowDistanceRecord"};
// UEconomyTrackingSubsystem (0x80, 0x84)
const Prop<float> k_total_earned{L"TotalMoneyEarned"};
const Prop<float> k_total_spent{L"TotalMoneySpent"};

const std::array<const Prop<float>*, core::k_station_counters.size()> k_props{
    &k_cash, &k_fuel_earned, &k_fuel_spent, &k_garage, &k_throw_record, &k_total_earned, &k_total_spent};

const LayoutTable k_layout{
    "station stats",
    {{L"/Script/GSS2.GSSGameState", {&k_cash, &k_fuel_earned, &k_fuel_spent, &k_garage, &k_throw_record}},
     {L"/Script/GSS2.EconomyTrackingSubsystem", {&k_total_earned, &k_total_spent}}}};

bool s_hold_logged = false;

} // namespace

bool StationCounters::check_layout() const
{
    return game::check_layout("stats", k_layout);
}

RC::Unreal::UObject* StationCounters::owner(std::size_t counter, double now)
{
    return m_objects.find(counter < core::k_game_state_counters ? L"GSSGameState" : k_economy_class, now);
}

core::CounterReading StationCounters::read(double now)
{
    core::CounterReading out{};
    for (std::size_t i = 0; i < k_props.size(); ++i)
    {
        out[i] = k_props[i]->get(owner(i, now));
    }
    return out;
}

bool StationCounters::write(std::uint8_t counter, float value, double now)
{
    return counter < k_props.size() && k_props[counter]->set(owner(counter, now), value);
}

EconomyTotalsHold::EconomyTotalsHold(RC::Unreal::UObject* economy) : m_economy(economy)
{
    const auto earned = k_total_earned.get(economy);
    const auto spent = k_total_spent.get(economy);
    if (earned && spent)
    {
        m_earned = *earned;
        m_spent = *spent;
        m_read = true;
    }
}

EconomyTotalsHold::~EconomyTotalsHold()
{
    if (!m_read)
    {
        return;
    }
    const float earned = k_total_earned.get(m_economy).value_or(m_earned);
    const float spent = k_total_spent.get(m_economy).value_or(m_spent);
    if (earned == m_earned && spent == m_spent)
    {
        return;
    }
    k_total_earned.set(m_economy, m_earned);
    k_total_spent.set(m_economy, m_spent);
    if (!std::exchange(s_hold_logged, true))
    {
        log_info("stats",
                 std::format("the wallet write moved the economy totals (earned {:.2f} to {:.2f}, spent {:.2f} "
                             "to {:.2f}); put back",
                             m_earned, earned, m_spent, spent));
    }
}

} // namespace gsscoop::game
