#include "StatCreditBook.h"

#include <cmath>

namespace gsscoop::core
{
namespace
{

constexpr std::array<std::string_view, k_stat_count> k_names{
    "SHOP_CUSTOMER_SERVED",
    "FUEL_CUSTOMER_SERVED",
    "TIP_TIMES",
    "CAR_TRUNK_LOCKPICK",
    "TRASH_PICKUP",
    "DECAL_CLEANED_BROOM",
    "DECORATION_FOUND",
    "PAINTING",
    "CARS_REPAIRED",
    "EXTERIOR_DECORATIONS_BOUGHT",
    "MONEY_EARNED",
    "HAPPY_EARNED",
    "POPULARITY_LEVEL",
    "CARS_WASHED",
    "WATER_VEHICLE_FUELED",
    "ICE_CREAM_CUSTOMERS_SERVED",
    "SACRIFICE_COCONUT",
    "SCUBA",
    "SURING",
    "TOILET",
    "SHOWER",
    "SACRIFICE_COCONUT_SPOT1",
    "SACRIFICE_COCONUT_SPOT2",
    "SACRIFICE_COCONUT_SPOT3",
    "DAYS_SINCE_VOLCANIC_ERUPTION",
    "DAYS_SINCE_DEATH",
    "SHADY_TRASH_PICKUP",
};

constexpr std::uint8_t k_money_earned = 10;
constexpr std::uint8_t k_happy_earned = 11;
constexpr std::uint8_t k_popularity_level = 12;
constexpr std::uint8_t k_days_since_eruption = 24;
constexpr std::uint8_t k_days_since_death = 25;

} // namespace

std::string_view stat_name(std::uint8_t stat)
{
    return stat < k_names.size() ? k_names[stat] : std::string_view("unknown stat");
}

bool station_stat(std::uint8_t stat)
{
    return stat == k_money_earned || stat == k_happy_earned || stat == k_popularity_level ||
           stat == k_days_since_eruption || stat == k_days_since_death;
}

float held_value(std::uint8_t stat, float amount, float current)
{
    if (stat == k_popularity_level || (stat == k_money_earned && !(amount > 0.f)))
    {
        return current;
    }
    return current - amount;
}

bool StatCreditBook::open(PlayerId player, const StatValues& before)
{
    if (m_open)
    {
        return false;
    }
    m_open = true;
    m_player = player;
    m_before = before;
    m_hooked = {};
    return true;
}

bool StatCreditBook::on_add(std::uint8_t stat, float amount)
{
    if (!m_open || stat >= k_stat_count || station_stat(stat) || !std::isfinite(amount))
    {
        return false;
    }
    m_hooked[stat] += amount;
    return true;
}

StatCreditBook::Closed StatCreditBook::close(const StatValues& after)
{
    Closed out;
    if (!m_open)
    {
        return out;
    }
    m_open = false;
    out.player = m_player;
    for (std::uint8_t stat = 0; stat < k_stat_count; ++stat)
    {
        if (station_stat(stat))
        {
            continue;
        }
        float amount = m_hooked[stat];
        const auto& before = m_before[stat];
        const auto& now = after[stat];
        if (before && now && std::isfinite(*now) && *now != *before)
        {
            // A drop is a held add the game didn't make; only a rise is something to credit.
            if (*now > *before)
            {
                amount += *now - *before;
            }
            out.restore.emplace_back(stat, *before);
        }
        const StatCreditMsg credit{stat, amount};
        if (credit.valid())
        {
            out.credits.push_back(credit);
        }
    }
    m_hooked = {};
    return out;
}

} // namespace gsscoop::core
