#include "CustomerHit.h"

#include "core/Bytes.h"

#include <cmath>

namespace gsscoop::core
{

Bytes encode_hit(float damage)
{
    ByteWriter w;
    w.f32(damage);
    return w.take();
}

std::optional<float> decode_hit(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    const float damage = r.f32();
    if (!r.ok() || !r.at_end() || !std::isfinite(damage) || damage <= 0.f || damage > k_max_hit_damage)
    {
        return std::nullopt;
    }
    return damage;
}

} // namespace gsscoop::core
