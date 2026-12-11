#include "Check.h"
#include "core/sync/PurchaseRefusal.h"

#include <string>

using namespace gsscoop::core;

TEST(purchase_refusal_round_trip)
{
    for (const Refusal why : {Refusal::Other, Refusal::Money, Refusal::Owned, Refusal::Items, Refusal::ContractPoints})
    {
        CHECK(decode_refusal(encode_refusal(why)) == why);
    }
}

TEST(purchase_refusal_bad_data_is_other)
{
    CHECK(decode_refusal(Bytes{}) == Refusal::Other);
    CHECK(decode_refusal(Bytes{1, 0}) == Refusal::Other);
    CHECK(decode_refusal(Bytes{10}) == Refusal::Other);
    CHECK(decode_refusal(Bytes{255}) == Refusal::Other);
}

TEST(purchase_refusal_from_buy_check)
{
    CHECK(refusal_of(BuyCheck::Money) == Refusal::Money);
    CHECK(refusal_of(BuyCheck::Owned) == Refusal::Owned);
    CHECK(refusal_of(BuyCheck::NotNext) == Refusal::NotNext);
    CHECK(refusal_of(BuyCheck::Locked) == Refusal::Locked);
    CHECK(refusal_of(BuyCheck::Level) == Refusal::StationLevel);
    CHECK(refusal_of(BuyCheck::Blueprints) == Refusal::Items);
    CHECK(refusal_of(BuyCheck::Unknown) == Refusal::Other);
    CHECK(refusal_of(BuyCheck::Ok) == Refusal::Other);
}

TEST(purchase_refusal_from_unlock_conditions)
{
    UnlockConditions met{true, true, true, true, true};
    CHECK(refusal_of(met) == Refusal::Other);
    met.contract_points = false;
    CHECK(refusal_of(met) == Refusal::ContractPoints);
    met.items = false;
    CHECK(refusal_of(met) == Refusal::Items);
    met.building_level = false;
    CHECK(refusal_of(met) == Refusal::BuildingLevel);
    met.quest = false;
    CHECK(refusal_of(met) == Refusal::Quest);
    met.money = false;
    CHECK(refusal_of(met) == Refusal::Money);
}

TEST(purchase_refusal_text)
{
    CHECK(refusal_text(ActionStatus::Accepted, Refusal::Money, false).empty());
    CHECK_EQ(refusal_text(ActionStatus::Denied, Refusal::Money, false), std::string("Not enough money."));
    CHECK_EQ(refusal_text(ActionStatus::Denied, Refusal::Owned, false), std::string("That's already bought."));
    CHECK(refusal_text(ActionStatus::Denied, Refusal::Owned, true).find("paid twice") != std::string::npos);
    CHECK(refusal_text(ActionStatus::TimedOut, Refusal::Other, false).find("nothing was bought") != std::string::npos);
    CHECK_EQ(refusal_text(ActionStatus::UnknownAction, Refusal::Other, false),
             std::string("The host couldn't make that purchase."));
    for (int code = 0; code <= static_cast<int>(Refusal::ContractPoints); ++code)
    {
        CHECK(!refusal_text(ActionStatus::Denied, static_cast<Refusal>(code), false).empty());
        CHECK(!refusal_text(ActionStatus::Denied, static_cast<Refusal>(code), true).empty());
    }
}
