#include "FuelTankSync.h"

#include "core/Bytes.h"
#include "core/protocol/Checks.h"

#include <algorithm>
#include <cmath>

namespace gsscoop::core
{
namespace
{

// Twice the fuel's price plus a flat amount, so tips and bonuses still pass.
constexpr float k_pay_factor = 2.f;
constexpr float k_pay_slack = 25.f;

} // namespace

std::optional<float> FuelTankSync::observe(float level)
{
    if (!m_known)
    {
        m_known = level;
        return std::nullopt;
    }
    const float delta = level - *m_known;
    if (std::fabs(delta) < k_epsilon)
    {
        return std::nullopt;
    }
    m_known = level;
    return delta;
}

float FuelTankSync::follow(float host_level, float local_level)
{
    const float unsent = m_known ? local_level - *m_known : 0.f;
    m_known = host_level;
    return std::fabs(unsent) < k_epsilon ? host_level : host_level + unsent;
}

float tank_target(float level, float delta, float capacity)
{
    const float wanted = std::max(level + delta, 0.f);
    return capacity > 0.f ? std::min(wanted, capacity) : wanted;
}

float fuel_pay_limit(float spent, float price)
{
    const float fuel = std::isfinite(spent) && spent > 0.f ? spent : 0.f;
    const float unit = std::isfinite(price) && price > 0.f ? price : 0.f;
    return fuel * unit * k_pay_factor + k_pay_slack;
}

Bytes encode_fuel_valve(const FuelValveArgs& args)
{
    ByteWriter w;
    w.vec3(args.pos);
    return w.take();
}

std::optional<FuelValveArgs> decode_fuel_valve(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    FuelValveArgs args;
    args.pos = r.vec3();
    if (!r.ok() || !r.at_end() || !plausible_pos(args.pos))
    {
        return std::nullopt;
    }
    return args;
}

} // namespace gsscoop::core
