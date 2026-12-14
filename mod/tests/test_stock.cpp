#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/StockSync.h"

#include <cstdint>

using namespace gsscoop::core;

namespace
{
const std::string k_food = "/Game/Blueprints/Items/Food/Food_1.Food_1_C";
const std::string k_soda = "/Game/Blueprints/Items/SoftDrinks/SoftDrink_2.SoftDrink_2_C";
} // namespace

TEST(stock_first_reading_is_the_baseline)
{
    StockSync s;
    CHECK(s.observe(7, {{k_food, 5}}).empty());
    CHECK(s.has_baseline(7));
    CHECK(!s.has_baseline(8));
    CHECK(s.observe(7, {{k_food, 5}}).empty());
}

TEST(stock_reports_restock_sale_and_new_items)
{
    StockSync s;
    s.observe(7, {{k_food, 5}});
    auto c = s.observe(7, {{k_food, 10}, {k_soda, 3}});
    CHECK_EQ(c.size(), std::size_t{2});
    CHECK(c[0].item == k_food && c[0].delta == 5 && c[0].amount == 10);
    CHECK(c[1].item == k_soda && c[1].delta == 3 && c[1].amount == 3);
    c = s.observe(7, {{k_food, 9}, {k_soda, 3}});
    CHECK_EQ(c.size(), std::size_t{1});
    CHECK(c[0].delta == -1);
}

TEST(stock_missing_item_counts_as_sold_out)
{
    StockSync s;
    s.observe(7, {{k_food, 2}, {k_soda, 1}});
    const auto c = s.observe(7, {{k_food, 2}});
    CHECK_EQ(c.size(), std::size_t{1});
    CHECK(c[0].item == k_soda && c[0].delta == -1 && c[0].amount == 0);
    CHECK_EQ(s.known_items(7), std::vector<std::string>{k_food});
}

TEST(stock_mod_writes_are_not_reported)
{
    StockSync s;
    s.observe(7, {{k_food, 2}});
    s.set_known(7, k_food, 8);
    s.set_known(7, k_soda, 0);
    CHECK(s.observe(7, {{k_food, 8}}).empty());
    s.reset();
    CHECK(!s.has_baseline(7));
}

TEST(stock_known_counts)
{
    StockSync s;
    CHECK_EQ(s.known(7, k_food), 0);
    s.observe(7, {{k_food, 4}, {k_soda, 0}});
    CHECK_EQ(s.known(7, k_food), 4);
    CHECK_EQ(s.known(7, k_soda), 0);
    s.set_known(7, k_food, 1);
    CHECK_EQ(s.known(7, k_food), 1);
    CHECK_EQ(s.known(8, k_food), 0);
}

TEST(stock_warehouse_messages_roundtrip_and_reject_bad_values)
{
    const auto contents = decode(encode(WarehouseContentsMsg{{{k_food, 40}, {k_soda, 12}}}));
    CHECK(contents.has_value());
    const auto& c = std::get<WarehouseContentsMsg>(*contents);
    CHECK(c.items.size() == 2 && c.items[1].item == k_soda && c.items[1].amount == 12);
    CHECK(decode(encode(WarehouseContentsMsg{})).has_value()); // an empty warehouse is valid

    const auto stock = decode(encode(WarehouseStockMsg{k_food, 7, 2, 40}));
    CHECK(stock && std::get<WarehouseStockMsg>(*stock).amount == 7);
    CHECK(std::get<WarehouseStockMsg>(*stock).by == 2 && std::get<WarehouseStockMsg>(*stock).seq == 40);
    const auto delta = decode(encode(WarehouseDeltaMsg{k_food, -5, 40}));
    CHECK(delta && std::get<WarehouseDeltaMsg>(*delta).delta == -5);
    CHECK(std::get<WarehouseDeltaMsg>(*delta).seq == 40);
    CHECK(!decode(encode(WarehouseDeltaMsg{k_food, 0})).has_value());
    CHECK(!decode(encode(WarehouseStockMsg{"", 3})).has_value());
}

TEST(stock_deltas_past_the_limit_are_rejected)
{
    for (const std::int32_t d : {k_max_stock_delta, -k_max_stock_delta})
    {
        CHECK(decode(encode(ShelfDeltaMsg{12, k_food, d})).has_value());
        CHECK(decode(encode(WarehouseDeltaMsg{k_food, d})).has_value());
    }
    for (const std::int32_t d : {k_max_stock_delta + 1, -k_max_stock_delta - 1, INT32_MAX, INT32_MIN})
    {
        CHECK(!decode(encode(ShelfDeltaMsg{12, k_food, d})).has_value());
        CHECK(!decode(encode(WarehouseDeltaMsg{k_food, d})).has_value());
    }
}

TEST(stock_messages_roundtrip_and_reject_bad_values)
{
    const ShelfContentsMsg contents{12, {{k_food, 4}, {k_soda, 0}}};
    const auto back = decode(encode(contents));
    CHECK(back.has_value());
    const auto& m = std::get<ShelfContentsMsg>(*back);
    CHECK(m.shelf == 12 && m.items.size() == 2 && m.items[0].item == k_food && m.items[0].amount == 4);

    const auto delta = decode(encode(ShelfDeltaMsg{12, k_food, -3, 9}));
    CHECK(delta && std::get<ShelfDeltaMsg>(*delta).delta == -3 && std::get<ShelfDeltaMsg>(*delta).seq == 9);
    const auto stock = decode(encode(ShelfStockMsg{12, k_food, 5, 3, 9}));
    CHECK(stock && std::get<ShelfStockMsg>(*stock).by == 3 && std::get<ShelfStockMsg>(*stock).seq == 9);
    CHECK(!decode(encode(ShelfDeltaMsg{12, k_food, 0})).has_value());
    CHECK(!decode(encode(ShelfStockMsg{12, k_food, -1})).has_value());
    CHECK(!decode(encode(ShelfStockMsg{k_no_entity, k_food, 1})).has_value());
    CHECK(!decode(encode(ShelfStockMsg{12, "", 1})).has_value());
}

TEST(stock_observe_matches_items_in_any_mix_of_old_and_new)
{
    StockSync s;
    s.observe(7, {{"b", 2}, {"d", 4}});
    const auto changes = s.observe(7, {{"a", 1}, {"b", 2}, {"c", 0}, {"e", 5}});
    CHECK_EQ(changes.size(), std::size_t{3});
    CHECK(changes.size() == 3 && changes[0].item == "a" && changes[0].delta == 1 && changes[0].amount == 1);
    CHECK(changes.size() == 3 && changes[1].item == "d" && changes[1].delta == -4 && changes[1].amount == 0);
    CHECK(changes.size() == 3 && changes[2].item == "e" && changes[2].delta == 5 && changes[2].amount == 5);
    CHECK(s.observe(7, {{"a", 1}, {"b", 2}, {"e", 5}}).empty());
    CHECK_EQ(s.known_items(7).size(), std::size_t{3});
    CHECK(s.known_counts(7) && s.known_counts(7)->size() == 3);
    CHECK(s.known_counts(8) == nullptr);
    s.forget(7);
    CHECK(!s.has_baseline(7));
}

TEST(stock_warehouse_contents_carry_more_than_255_items)
{
    WarehouseContentsMsg big;
    for (int i = 0; i < 700; ++i)
    {
        big.items.push_back(ShelfItem{"/Game/Items/Item_" + std::to_string(i), i});
    }
    bool truncated = true;
    const Bytes bytes = encode(big, truncated);
    CHECK(!truncated);
    CHECK(bytes.size() > 3 && bytes[1] == 0xBC && bytes[2] == 0x02); // u16 count, little-endian 700
    const auto back = decode(bytes);
    CHECK(back.has_value());
    const auto& items = std::get<WarehouseContentsMsg>(*back).items;
    CHECK_EQ(items.size(), std::size_t{700});
    CHECK(items.size() == 700 && items[255].amount == 255 && items[256].item == "/Game/Items/Item_256");
    CHECK(items.size() == 700 && items[699].amount == 699);

    Bytes cut = bytes;
    cut.resize(cut.size() - 1);
    CHECK(!decode(cut).has_value());
}
