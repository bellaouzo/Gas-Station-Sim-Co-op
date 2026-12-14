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
    r.set_stock(7, k_food, 5, 0);
    const auto due = r.take_due(false);
    CHECK(due.size() == 1 && due[0] == 7);
    const auto applied = r.apply(7, store.counts, store.setter(), 0.0);
    CHECK(applied.done && applied.local.empty());
    CHECK_EQ(store.counts[k_food], 5);
    CHECK_EQ(r.known(7, k_food), 5);
    CHECK(r.take_due(true).empty());
    CHECK(r.observe(7, store.counts).empty()); // the host's count isn't reported back
}

TEST(stock_replica_full_contents_clear_unlisted_items)
{
    StockReplica r;
    FakeStore store{{{k_food, 2}, {k_soda, 4}}};
    r.observe(7, store.counts);
    r.set_contents(7, {{k_food, 3}});
    CHECK(r.apply(7, store.counts, store.setter(), 0.0).done);
    CHECK_EQ(store.counts[k_food], 3);
    CHECK_EQ(store.counts[k_soda], 0);
}

TEST(stock_replica_stock_merges_into_waiting_contents)
{
    StockReplica r;
    FakeStore store{{{k_soda, 4}}};
    r.observe(7, store.counts);
    r.set_contents(7, {{k_food, 3}});
    r.set_stock(7, k_soda, 1, 0);
    CHECK(r.apply(7, store.counts, store.setter(), 0.0).done);
    CHECK_EQ(store.counts[k_food], 3);
    CHECK_EQ(store.counts[k_soda], 1);
}

TEST(stock_replica_reports_local_changes_before_overwriting)
{
    StockReplica r;
    FakeStore store{{{k_food, 5}}};
    r.observe(7, store.counts);
    store.counts[k_food] = 4; // a customer took one since the last poll
    r.set_stock(7, k_soda, 2, 0);
    const auto applied = r.apply(7, store.counts, store.setter(), 0.0);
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
    CHECK(!r.apply(7, store.counts, store.setter(), 0.0).done);
    CHECK_EQ(r.known(7, k_food), 3);
    CHECK(r.take_due(false).empty()); // nothing new from the host
    const auto due = r.take_due(true);
    CHECK(due.size() == 1 && due[0] == 7);
    store.broken.clear();
    CHECK(r.apply(7, store.counts, store.setter(), 0.0).done);
    CHECK_EQ(store.counts[k_soda], 2);
    CHECK(r.take_due(true).empty());
}

TEST(stock_replica_due_lists_only_fresh_stores)
{
    StockReplica r;
    r.set_stock(7, k_food, 1, 0);
    r.set_stock(9, k_food, 1, 0);
    CHECK(r.has_fresh());
    CHECK_EQ(r.take_due(false).size(), std::size_t{2});
    CHECK(!r.has_fresh());
    r.set_stock(9, k_soda, 1, 0);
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

TEST(stock_replica_holds_a_host_count_older_than_a_change_just_found)
{
    StockReplica r;
    FakeStore store{{{k_food, 10}}};
    r.observe(7, store.counts);
    store.counts[k_food] = 9; // taken here, not polled yet
    r.set_stock(7, k_food, 10, 0);
    auto applied = r.apply(7, store.counts, store.setter(), 1.0);
    CHECK(applied.done && applied.held == 1 && applied.local.size() == 1);
    CHECK_EQ(store.counts[k_food], 9);
    CHECK_EQ(r.waiting(), std::size_t{1});
    const std::uint32_t seq = r.sent(7, k_food, 1.0);
    r.set_stock(7, k_food, 9, seq); // the host's answer
    applied = r.apply(7, store.counts, store.setter(), 1.2);
    CHECK(applied.done && applied.held == 0 && applied.local.empty());
    CHECK_EQ(store.counts[k_food], 9);
    CHECK_EQ(r.waiting(), std::size_t{0});
}

TEST(stock_replica_quick_changes_never_go_back_to_an_older_answer)
{
    StockReplica r;
    FakeStore store{{{k_food, 10}}};
    r.observe(7, store.counts);
    std::uint32_t seqs[2]{};
    for (int i = 0; i < 2; ++i)
    {
        store.counts[k_food] -= 1;
        CHECK_EQ(r.observe(7, store.counts).size(), std::size_t{1});
        seqs[i] = r.sent(7, k_food, 1.0 + i * 0.5);
    }
    r.set_stock(7, k_food, 9, seqs[0]); // the answer to the first change; the second is still on its way
    auto applied = r.apply(7, store.counts, store.setter(), 1.6);
    CHECK(applied.held == 1);
    CHECK_EQ(store.counts[k_food], 8);
    r.set_stock(7, k_food, 8, seqs[1]);
    applied = r.apply(7, store.counts, store.setter(), 1.7);
    CHECK(applied.done && applied.held == 0);
    CHECK_EQ(store.counts[k_food], 8);
    CHECK_EQ(r.waiting(), std::size_t{0});
}

TEST(stock_replica_takes_the_host_count_when_no_answer_comes)
{
    StockReplica r;
    FakeStore store{{{k_food, 10}}};
    r.observe(7, store.counts);
    std::uint32_t first = 0;
    for (int i = 0; i < 2; ++i)
    {
        store.counts[k_food] -= 1;
        r.observe(7, store.counts);
        const std::uint32_t seq = r.sent(7, k_food, 1.0);
        first = first == 0 ? seq : first;
    }
    r.set_stock(7, k_food, 9, first);
    CHECK(r.apply(7, store.counts, store.setter(), 1.5).held == 1);
    CHECK_EQ(store.counts[k_food], 8);
    const auto applied = r.apply(7, store.counts, store.setter(), 1.0 + EchoGuard::k_settle);
    CHECK(applied.done && applied.held == 0);
    CHECK_EQ(store.counts[k_food], 9);
    CHECK_EQ(r.known(7, k_food), 9);
}

TEST(stock_replica_holds_a_host_count_from_elsewhere_until_the_answer)
{
    StockReplica r;
    FakeStore store{{{k_food, 10}}};
    r.observe(7, store.counts);
    store.counts[k_food] = 15; // restocked here
    CHECK_EQ(r.observe(7, store.counts).size(), std::size_t{1});
    const std::uint32_t seq = r.sent(7, k_food, 1.0);
    // A customer took one on the host before the restock reached it. That count is not the answer, and
    // applying it would show 9 here until the answer came.
    r.set_stock(7, k_food, 9, 0);
    auto applied = r.apply(7, store.counts, store.setter(), 1.1);
    CHECK(applied.done && applied.held == 1);
    CHECK_EQ(store.counts[k_food], 15);
    r.set_stock(7, k_food, 9, 0);
    CHECK_EQ(r.apply(7, store.counts, store.setter(), 1.2).held, std::size_t{1});
    CHECK_EQ(store.counts[k_food], 15);
    r.set_stock(7, k_food, 14, seq);
    applied = r.apply(7, store.counts, store.setter(), 1.3);
    CHECK(applied.done && applied.held == 0 && applied.local.empty());
    CHECK_EQ(store.counts[k_food], 14);
    CHECK_EQ(r.waiting(), std::size_t{0});
    r.set_stock(7, k_food, 13, 0); // after the answer, host counts apply at once
    CHECK_EQ(r.apply(7, store.counts, store.setter(), 1.4).held, std::size_t{0});
    CHECK_EQ(store.counts[k_food], 13);
}

TEST(stock_replica_full_contents_never_wait)
{
    StockReplica r;
    FakeStore store{{{k_food, 10}}};
    r.observe(7, store.counts);
    store.counts[k_food] = 8;
    r.observe(7, store.counts);
    r.sent(7, k_food, 1.0);
    const std::uint32_t seq = r.sent(7, k_food, 1.0);
    r.set_contents(7, {{k_food, 3}});
    const auto applied = r.apply(7, store.counts, store.setter(), 1.1);
    CHECK(applied.done && applied.held == 0);
    CHECK_EQ(store.counts[k_food], 3);
    r.set_stock(7, k_food, 4, seq); // answers after the contents apply at once
    CHECK(r.apply(7, store.counts, store.setter(), 1.2).held == 0);
    CHECK_EQ(store.counts[k_food], 4);
}

TEST(stock_replica_drops_a_store_that_is_no_longer_listed)
{
    StockReplica r;
    r.observe(7, {{k_food, 2}});
    r.observe(8, {{k_soda, 1}});
    r.set_stock(9, k_food, 4, 0); // named by the host before its entity is known here
    std::set<NetId> listed{7, 8};
    const auto is_listed = [&](NetId id) { return listed.contains(id); };
    CHECK(r.drop_unlisted(is_listed).empty());
    CHECK_EQ(r.waiting(), std::size_t{1});
    listed = {8, 9};
    const auto gone = r.drop_unlisted(is_listed);
    CHECK(gone.size() == 1 && gone[0] == 7);
    CHECK(!r.has_baseline(7) && r.has_baseline(8));
    CHECK_EQ(r.known_all().size(), std::size_t{1});
    listed = {8};
    r.set_stock(9, k_soda, 1, 0);
    CHECK_EQ(r.drop_unlisted(is_listed).size(), std::size_t{1});
    CHECK_EQ(r.waiting(), std::size_t{0});
    CHECK(!r.has_fresh());
}
