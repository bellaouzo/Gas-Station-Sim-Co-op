#include "ToolPresets.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

namespace gsscoop::core
{
namespace
{

constexpr float k_default_max = 1000.f;
constexpr float k_default_block = 0.1f;
constexpr float k_above_block = 0.05f;

} // namespace

RegisterWear register_dirt(RegisterDirt dirt, float max, float block)
{
    if (max <= 0.f)
    {
        max = k_default_max;
    }
    if (block <= 0.f || block >= max)
    {
        block = max * k_default_block;
    }
    float current = max;
    switch (dirt)
    {
    case RegisterDirt::Clean:
        current = max;
        break;
    case RegisterDirt::Half:
        current = max * 0.5f;
        break;
    case RegisterDirt::AlmostBlocked:
        current = std::min(max, block + max * k_above_block);
        break;
    case RegisterDirt::Blocked:
        current = block * 0.5f;
        break;
    }
    return RegisterWear{current, max, current < block};
}

const char* register_dirt_text(RegisterDirt dirt)
{
    switch (dirt)
    {
    case RegisterDirt::Clean:
        return "clean";
    case RegisterDirt::Half:
        return "half dirty";
    case RegisterDirt::AlmostBlocked:
        return "almost blocked";
    case RegisterDirt::Blocked:
        return "blocked";
    }
    return "";
}

int spawn_count(GiveAmount amount, int most)
{
    const auto count = amount_count(amount, most);
    return static_cast<int>(std::clamp<std::int64_t>(count, 1, std::max(most, 1)));
}

std::vector<Vec3> scatter_around(const Vec3& center, int count, float inner, float outer, std::uint32_t seed)
{
    std::vector<Vec3> out;
    if (count <= 0)
    {
        return out;
    }
    std::mt19937 rng{seed};
    std::uniform_real_distribution<float> unit(0.f, 1.f);
    const float step = 2.f * std::numbers::pi_v<float> / static_cast<float>(count);
    for (int i = 0; i < count; ++i)
    {
        const float angle = step * (static_cast<float>(i) + 0.8f * unit(rng));
        const float distance = inner + (outer - inner) * unit(rng);
        out.push_back(Vec3{center.x + std::cos(angle) * distance, center.y + std::sin(angle) * distance, center.z});
    }
    return out;
}

float tank_change(float level, float capacity, float fraction)
{
    return std::max(capacity, 0.f) * std::clamp(fraction, 0.f, 1.f) - level;
}

float pump_pressure(PumpLevel level, float max)
{
    max = std::max(max, 0.f);
    switch (level)
    {
    case PumpLevel::Full:
        return max;
    case PumpLevel::Half:
        return max * 0.5f;
    case PumpLevel::Low:
        return max * 0.1f;
    case PumpLevel::Empty:
        return 0.f;
    }
    return max;
}

const char* pump_level_text(PumpLevel level)
{
    switch (level)
    {
    case PumpLevel::Full:
        return "full";
    case PumpLevel::Half:
        return "half";
    case PumpLevel::Low:
        return "low";
    case PumpLevel::Empty:
        return "empty";
    }
    return "";
}

int vehicle_limit(int current, GiveAmount amount, bool raise)
{
    const int step = static_cast<int>(amount_count(amount, 50));
    return std::clamp(raise ? current + step : current - step, 1, k_most_vehicles);
}

} // namespace gsscoop::core
