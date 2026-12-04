#include "FuelPriceSync.h"

#include "core/Bytes.h"

#include <cmath>

namespace gsscoop::core
{

Bytes encode_fuel_price(const FuelPriceArgs& args)
{
    ByteWriter w;
    w.u8(args.fuel_type);
    w.u8(args.reset ? 1 : 0);
    w.f32(args.reset ? 0.f : args.price);
    return w.take();
}

std::optional<FuelPriceArgs> decode_fuel_price(std::span<const std::uint8_t> data)
{
    ByteReader r(data);
    FuelPriceArgs args;
    args.fuel_type = r.u8();
    const std::uint8_t reset = r.u8();
    args.price = r.f32();
    if (!r.ok() || !r.at_end() || args.fuel_type >= k_fuel_type_count || reset > 1)
    {
        return std::nullopt;
    }
    args.reset = reset == 1;
    if (!args.reset && !(std::isfinite(args.price) && args.price > 0.f && args.price < k_max_fuel_price))
    {
        return std::nullopt;
    }
    return args;
}

} // namespace gsscoop::core
