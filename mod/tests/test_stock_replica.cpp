#include "Check.h"

#include "core/sync/StockReplica.h"

#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <string>

using namespace gsscoop::core;

namespace
{

const std::string k_food = "/Game/Blueprints/Items/Food/Food_1.Food_1_C";
const std::string k_soda = "/Game/Blueprints/Items/SoftDrinks/SoftDrink_2.SoftDrink_2_C";

// A store in the game: sets always land unless the item is in broken.
struct FakeStore
{
    StockCounts counts;
    std::set<std::string> broken;

    StockReplica::SetFn setter()
    {
        return [this](const std::string& item, std::int32_t target) -> std::optional<std::int32_t> {
            if (broken.contains(item))
            {
                return std::nullopt;
            }
            counts[item] = target;
            return target;
        };
    }
};

} // namespace

TEST(stock_replica_applies_host_counts_once)
{
    StockReplica r;
    FakeStore store{{{k_food, 2}}};
    r.observe(7, store.counts);
    r.set_stock(7, k_food, 5);
    const auto due = r.take_due(false);
    CHECK(due.size() == 1 && due[0] == 7);
    const auto applied = r.apply(7, store.counts, store.setter());
    CHECK(applied.done && applied.local.empty());
    CHECK_EQ(store.counts[k_food], 5);
    CHECK_EQ(r.known(7, k_food), 5);
    CHECK(r.take_due(true).empty());
    CHECK(r.observe(7, store.counts).empty());  // the host's count isn't reported back
}

TEST(stock_replica_full_contents_clear_unlisted_items)
{
    StockReplica r;
    FakeStore store{{{k_food, 2}, {k_soda, 4}}};
    r.observe(7, store.counts);
    r.set_contents(7, {{k_food, 3}});
    CHECK(r.apply(7, store.counts, store.setter()).done);
    CHECK_EQ(store.counts[k_food], 3);
    CHECK_EQ(store.counts[k_soda], 0);
}

TEST(stock_replica_stock_merges_into_waiting_contents)
{
    StockReplica r;
    FakeStore store{{{k_soda, 4}}};
    r.observe(7, store.counts);
    r.set_contents(7, {{k_food, 3}});
    r.set_stock(7, k_soda, 1);
    CHECK(r.apply(7, store.counts, store.setter()).done);
    CHECK_EQ(store.counts[k_food], 3);
    CHECK_EQ(store.counts[k_soda], 1);
}

TEST(stock_replica_reports_local_changes_before_overwriting)
{
    StockReplica r;
    FakeStore store{{{k_food, 5}}};
    r.observe(7, store.counts);
    store.counts[k_food] = 4;  // a customer took one since the last poll
    r.set_stock(7, k_soda, 2);
    const auto applied = r.apply(7, store.counts, store.setter());
    CHECK(applied.local.size() == 1 && applied.local[0].item == k_food && applied.local[0].delta == -1);
    CHECK_EQ(store.counts[k_soda], 2);
}

TEST(stock_replica_keeps_what_failed_for_the_next_try)
{
    StockReplica r;
    FakeStore store;
    store.broken.insert(k_soda);
    r.set_contents(7, {{k_food, 3}, {k_soda, 2}});
    CHECK_EQ(r.take_due(false).size(), std::size_t{1});
    CHECK(!r.apply(7, store.counts, store.setter()).done);
    CHECK_EQ(r.known(7, k_food), 3);
    CHECK(r.take_due(false).empty());  // nothing new from the host
    const auto due = r.take_due(true);
    CHECK(due.size() == 1 && due[0] == 7);
    store.broken.clear();
    CHECK(r.apply(7, store.counts, store.setter()).done);
    CHECK_EQ(store.counts[k_soda], 2);
    CHECK(r.take_due(true).empty());
}

TEST(stock_replica_due_lists_only_fresh_stores)
{
    StockReplica r;
    r.set_stock(7, k_food, 1);
    r.set_stock(9, k_food, 1);
    CHECK(r.has_fresh());
    CHECK_EQ(r.take_due(false).size(), std::size_t{2});
    CHECK(!r.has_fresh());
    r.set_stock(9, k_soda, 1);
    const auto due = r.take_due(false);
    CHECK(due.size() == 1 && due[0] == 9);
    CHECK_EQ(r.take_due(true).size(), std::size_t{2});
    r.reset();
    CHECK(r.take_due(true).empty());
}

TEST(stock_replica_target_stays_in_range)
{
    constexpr std::int32_t k_max = std::numeric_limits<std::int32_t>::max();
    CHECK_EQ(StockReplica::target(5, 3), 8);
    CHECK_EQ(StockReplica::target(5, -9), 0);
    CHECK_EQ(StockReplica::target(k_max - 1, 5), k_max);
}
