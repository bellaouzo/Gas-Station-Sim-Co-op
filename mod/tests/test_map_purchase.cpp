#include "Check.h"
#include "core/sync/BuildingSync.h"
#include "core/sync/MapPurchase.h"

#include <limits>
#include <string>

using namespace gsscoop::core;

namespace
{

MapOffer offer(float price)
{
    MapOffer o;
    o.map = "Camera_Picnic_Sector_0";
    o.has_row = true;
    o.price = price;
    o.min_level = 2;
    return o;
}

} // namespace

TEST(map_purchase_ok_when_affordable)
{
    CHECK(check_buy(offer(500.f), 2, 500.f) == BuyCheck::Ok);
    CHECK(check_buy(offer(0.f), 3, 0.f) == BuyCheck::Ok);
}

TEST(map_purchase_refuses_in_order)
{
    MapOffer o = offer(500.f);
    o.owned = true;
    o.next = false;
    CHECK(check_buy(o, 0, 0.f) == BuyCheck::Owned);
    o.owned = false;
    CHECK(check_buy(o, 0, 0.f) == BuyCheck::NotNext);
    o.next = true;
    o.unlocked = false;
    CHECK(check_buy(o, 0, 0.f) == BuyCheck::Locked);
    o.unlocked = true;
    CHECK(check_buy(o, 1, 0.f) == BuyCheck::Level);
    o.blueprints = 2;
    CHECK(check_buy(o, 2, 1000.f) == BuyCheck::Blueprints);
    o.blueprints = 0;
    CHECK(check_buy(o, 2, 499.99f) == BuyCheck::Money);
    CHECK(check_buy(o, 2, std::numeric_limits<float>::quiet_NaN()) == BuyCheck::Money);
}

TEST(map_purchase_unknown_without_name_or_price)
{
    MapOffer o = offer(100.f);
    o.has_row = false;
    CHECK(check_buy(o, 5, 1000.f) == BuyCheck::Unknown);
    o = offer(-1.f);
    CHECK(check_buy(o, 5, 1000.f) == BuyCheck::Unknown);
    o = offer(std::numeric_limits<float>::infinity());
    CHECK(check_buy(o, 5, 1000.f) == BuyCheck::Unknown);
    o = offer(100.f);
    o.map = "None";
    CHECK(check_buy(o, 5, 1000.f) == BuyCheck::Unknown);
    o.map.clear();
    CHECK(check_buy(o, 5, 1000.f) == BuyCheck::Unknown);
    CHECK(std::string(buy_check_text(BuyCheck::Money)) == "there isn't enough money");
}

TEST(map_purchase_pending_blocks_repeat_clicks)
{
    PendingBuys pending;
    CHECK(pending.add("Camper_02", 10.0));
    CHECK(!pending.add("Camper_02", 11.0));
    CHECK(pending.contains("Camper_02", 11.0));
    CHECK(pending.add("Camera_FerrisWheel", 11.0));
    pending.done("Camper_02");
    CHECK(!pending.contains("Camper_02", 11.0));
    CHECK(pending.add("Camper_02", 12.0));
    CHECK(!pending.contains("Camera_FerrisWheel", 11.0 + PendingBuys::k_timeout));
    CHECK(pending.add("Camera_FerrisWheel", 11.0 + PendingBuys::k_timeout));
    pending.clear();
    CHECK(!pending.contains("Camper_02", 12.0));
}

TEST(map_purchase_ids_are_distinct)
{
    CHECK(k_action_buy_decoration != k_action_buy_camper);
    CHECK(k_action_buy_decoration != k_action_map_bought);
    CHECK_EQ(decode_name_arg(encode_name_arg("Camper_02")).value_or(""), std::string("Camper_02"));
}

TEST(map_purchase_sector_events)
{
    CHECK(sector_building("Parking").value_or(0) == 6);
    CHECK(sector_building("parking").value_or(0) == 6);
    CHECK(sector_building("Bus Stop").value_or(0) == 19);
    CHECK(sector_building("Trailers").value_or(0) == 18);
    CHECK(sector_building("Toilet").value_or(0) == 17);
    CHECK(!sector_building("Picnic"));
    CHECK(!sector_building(""));
    CHECK(announces_decoration(1, false));
    CHECK(!announces_decoration(1, true));
    CHECK(!announces_decoration(0, false));
}
