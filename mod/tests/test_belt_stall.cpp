#include "Check.h"
#include "core/sync/BeltStall.h"

using namespace gsscoop::core;

using Change = BeltStall::Change;

TEST(belt_stall_quiet_while_products_come)
{
    BeltStall b;
    CHECK(b.update({5, 0.5f, 2.f}) == Change::None);
    CHECK(b.update({5, 4.9f, 2.f}) == Change::None); // within the longest gap plus the grace
    CHECK(b.update({4, 0.1f, 2.f}) == Change::None);
    CHECK(!b.stalled());
}

TEST(belt_stall_reports_once_then_every_grace)
{
    BeltStall b;
    CHECK(b.update({3, 5.5f, 2.f}) == Change::Stalled);
    CHECK(b.stalled());
    CHECK(b.update({3, 6.f, 2.f}) == Change::None);
    CHECK(b.update({3, 8.4f, 2.f}) == Change::None);
    CHECK(b.update({3, 8.5f, 2.f}) == Change::StillStalled);
    CHECK(b.update({3, 9.f, 2.f}) == Change::None);
    CHECK(b.update({3, 11.6f, 2.f}) == Change::StillStalled);
}

TEST(belt_stall_resumes_on_a_spawn)
{
    BeltStall b;
    CHECK(b.update({3, 6.f, 2.f}) == Change::Stalled);
    CHECK(b.update({2, 0.f, 2.f}) == Change::Resumed);
    CHECK(!b.stalled());
    CHECK(b.update({2, 1.f, 2.f}) == Change::None);
    CHECK(b.update({2, 6.f, 2.f}) == Change::Stalled);
}

TEST(belt_stall_ignores_an_empty_basket)
{
    BeltStall b;
    CHECK(b.update({0, 30.f, 2.f}) == Change::None);
    CHECK(b.update({2, 30.f, 2.f}) == Change::Stalled);
    CHECK(b.update({0, 31.f, 2.f}) == Change::Resumed); // the last product came on
}

TEST(belt_stall_time_is_belt_time)
{
    // The register's clock stops with the belt, so the same reading never stalls however long it lasts.
    BeltStall b;
    for (int i = 0; i < 100; ++i)
    {
        CHECK(b.update({4, 1.5f, 2.f}) == Change::None);
    }
}

TEST(belt_stall_reset_forgets)
{
    BeltStall b;
    CHECK(b.update({1, 10.f, 0.f}) == Change::Stalled);
    b.reset();
    CHECK(!b.stalled());
    CHECK(b.update({1, 10.f, 0.f}) == Change::Stalled);
    CHECK(b.update({1, 10.f, -1.f}) == Change::None); // a bad gap counts as none
}

TEST(belt_blocker_only_loose_products_go)
{
    CHECK(loose_product({true, false, false, false}));
    CHECK(!loose_product({false, false, false, false})); // a box, a tool or anything else that isn't a product
    CHECK(!loose_product({true, true, false, false}));   // the running checkout's own
    CHECK(!loose_product({true, false, true, false}));   // in a hand
    CHECK(!loose_product({true, false, false, true}));   // the item sync would bring it back
}
