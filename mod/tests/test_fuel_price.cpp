#include "Check.h"

#include "core/Bytes.h"
#include "core/sync/FuelPriceSync.h"

#include <limits>

using namespace gsscoop::core;

TEST(fuel_price_args_round_trip)
{
    const auto set = decode_fuel_price(encode_fuel_price(FuelPriceArgs{0, false, 2.89f}));
    CHECK(set.has_value());
    CHECK(set->fuel_type == 0);
    CHECK(!set->reset);
    CHECK(set->price == 2.89f);
    const auto reset = decode_fuel_price(encode_fuel_price(FuelPriceArgs{1, true, 0.f}));
    CHECK(reset.has_value());
    CHECK(reset->fuel_type == 1);
    CHECK(reset->reset);
}

TEST(fuel_price_args_reject_bad_input)
{
    CHECK(!decode_fuel_price(encode_fuel_price(FuelPriceArgs{2, false, 2.f})).has_value());
    CHECK(!decode_fuel_price(encode_fuel_price(FuelPriceArgs{0, false, 0.f})).has_value());
    CHECK(!decode_fuel_price(encode_fuel_price(FuelPriceArgs{0, false, -1.f})).has_value());
    CHECK(!decode_fuel_price(encode_fuel_price(FuelPriceArgs{0, false, k_max_fuel_price})).has_value());
    CHECK(!decode_fuel_price(encode_fuel_price(FuelPriceArgs{0, false, std::numeric_limits<float>::quiet_NaN()}))
               .has_value());
    Bytes extra = encode_fuel_price(FuelPriceArgs{0, false, 2.f});
    extra.push_back(0);
    CHECK(!decode_fuel_price(extra).has_value());
    Bytes short_args = encode_fuel_price(FuelPriceArgs{0, false, 2.f});
    short_args.pop_back();
    CHECK(!decode_fuel_price(short_args).has_value());
    ByteWriter w;
    w.u8(0);
    w.u8(2);
    w.f32(2.f);
    CHECK(!decode_fuel_price(w.take()).has_value());
}
