#include "Check.h"
#include "core/Every.h"
#include "core/Layout.h"

using namespace gsscoop::core;

TEST(layout_size_matches_or_names_the_difference)
{
    CHECK(size_problem("CashShop", "bMinigameActive", 1, 1).empty());
    CHECK_EQ(size_problem("CashShop", "bMinigameActive", 1, std::nullopt),
             std::string("CashShop has no bMinigameActive"));
    CHECK_EQ(size_problem("Shelf", "Products", 16, 24), std::string("Shelf.Products is 24 bytes, expected 16"));
}

TEST(layout_stride_is_compared_in_hex)
{
    CHECK(stride_problem("CashShop", "ProductsToScan", 0x10, 0x10).empty());
    CHECK_EQ(stride_problem("CashShop", "ProductsToScan", 0x10, 0x18),
             std::string("CashShop.ProductsToScan entries are 0x18 bytes, expected 0x10"));
}

TEST(layout_entry_field_checks_offset_and_size)
{
    CHECK(field_problem("CashShopProduct", "ItemAmount", {0x8, 4}, FieldLayout{0x8, 4}).empty());
    CHECK_EQ(field_problem("CashShopProduct", "ItemAmount", {0x8, 4}, std::nullopt),
             std::string("CashShopProduct has no ItemAmount"));
    CHECK(!field_problem("CashShopProduct", "ItemAmount", {0x8, 4}, FieldLayout{0xC, 4}).empty());
    CHECK(!field_problem("CashShopProduct", "ItemAmount", {0x8, 4}, FieldLayout{0x8, 8}).empty());
}

TEST(layout_report_is_one_line_per_feature)
{
    LayoutReport r("register checkout");
    r.add("");
    CHECK(r.ok());
    r.add("CashShop has no ProductsToScan");
    r.add("CashShop has no ProductsToScan"); // the same property in two tables
    r.add("Shelf.Products is 24 bytes, expected 16");
    CHECK(!r.ok());
    CHECK_EQ(r.problems().size(), std::size_t{2});
    CHECK_EQ(r.line(), std::string("register checkout is off, the game's layout changed: CashShop has no "
                                   "ProductsToScan; Shelf.Products is 24 bytes, expected 16"));
}

TEST(every_is_due_first_then_once_per_interval)
{
    Every e(0.5);
    CHECK(e.due(10.0));
    CHECK(!e.due(10.2));
    CHECK(e.waiting(10.4));
    CHECK(e.due(10.5));
    CHECK(!e.due(10.9));
    e.reset();
    CHECK(e.due(10.9));
    e.wait(20.0);
    CHECK(!e.due(20.4));
    CHECK(e.due(20.5));
}
