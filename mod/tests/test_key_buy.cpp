#include "Check.h"
#include "core/sync/KeyBuySync.h"

#include <string>

using namespace gsscoop::core;

namespace
{

const std::string k_bag = "/Game/Blueprints/KeyItems/BigTrashBag_BP.BigTrashBag_BP_C";
const std::string k_brush = "/Game/Blueprints/KeyItems/PaintBrush_BP.PaintBrush_BP_C";

} // namespace

TEST(key_buy_counts_once)
{
    KeyBuySync sync;
    CHECK(sync.add(k_bag));
    CHECK(!sync.add(k_bag));
    CHECK(sync.add(k_brush));
    CHECK_EQ(sync.items().size(), std::size_t{2});
    CHECK(sync.has(k_bag));
    CHECK(!sync.add(""));
    CHECK(!sync.add(std::string(300, 'a')));
}

TEST(key_buy_receive_returns_only_new_items)
{
    KeyBuySync sync;
    auto fresh = sync.receive({k_bag});
    CHECK_EQ(fresh.size(), std::size_t{1});
    fresh = sync.receive({k_bag, k_brush});
    CHECK_EQ(fresh.size(), std::size_t{1});
    CHECK(fresh[0] == k_brush);
    CHECK(sync.receive({k_bag, k_brush}).empty());
}

TEST(key_buy_reports_an_item_once)
{
    KeyBuySync sync;
    CHECK(sync.report(k_bag));
    CHECK(!sync.report(k_bag));
    sync.receive({k_brush});
    // already on the host's list, so the host knows
    CHECK(!sync.report(k_brush));
    CHECK(!sync.report(""));
    sync.reset();
    CHECK(sync.report(k_bag));
    CHECK(!sync.has(k_brush));
}

TEST(key_buy_receive_skips_this_players_own_purchase)
{
    KeyBuySync sync;
    CHECK(sync.report(k_bag));
    const auto fresh = sync.receive({k_bag, k_brush});
    CHECK_EQ(fresh.size(), std::size_t{1});
    CHECK(fresh[0] == k_brush);
    CHECK(sync.has(k_bag));
    CHECK(!sync.report(k_bag));
}

TEST(key_buy_list_is_capped)
{
    KeyBuySync sync;
    for (std::size_t i = 0; i < k_max_key_buys; ++i)
    {
        CHECK(sync.add("/Game/K" + std::to_string(i)));
    }
    CHECK(!sync.add("/Game/One.More_C"));
    CHECK((KeyItemsBoughtMsg{sync.items()}.valid()));
}

TEST(key_buy_messages_reject_bad_values)
{
    CHECK((KeyItemBoughtMsg{k_bag}.valid()));
    CHECK(!(KeyItemBoughtMsg{""}.valid()));
    CHECK(!(KeyItemBoughtMsg{std::string(300, 'a')}.valid()));
    CHECK((KeyItemsBoughtMsg{}.valid()));
    CHECK((KeyItemsBoughtMsg{{k_bag, k_brush}}.valid()));
    CHECK(!(KeyItemsBoughtMsg{{k_bag, ""}}.valid()));
}
