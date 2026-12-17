#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/ChartSync.h"

#include <string>
#include <variant>
#include <vector>

using namespace gsscoop::core;

namespace
{

ChartScan scan_of(std::vector<ChartKey> keys)
{
    return keys;
}

void deliver(ChartReplica& replica, const std::string& key, const std::string& text)
{
    for (const auto& part : split_chart_entry(key, text))
    {
        replica.on_part(part);
    }
}

} // namespace

TEST(chart_entry_splits_into_parts_and_joins_again)
{
    const std::string text(k_chart_part_size * 2 + 10, 'a');
    const auto parts = split_chart_entry("3_0", text);
    CHECK_EQ(parts.size(), std::size_t{3});
    CHECK(!parts[0].last && !parts[1].last && parts[2].last);
    CHECK_EQ(parts[2].part, std::uint8_t{2});
    ChartReplica replica;
    replica.on_keys({"3_0"});
    CHECK(!replica.on_part(parts[0]));
    CHECK(!replica.on_part(parts[1]));
    CHECK(replica.on_part(parts[2]));
    CHECK(replica.text("3_0") && *replica.text("3_0") == text);
}

TEST(chart_entry_too_long_is_not_split)
{
    const std::string text(k_chart_part_size * k_max_chart_parts + 1, 'a');
    CHECK(split_chart_entry("3_0", text).empty());
    CHECK_EQ(split_chart_entry("3_0", "").size(), std::size_t{1});
}

TEST(chart_missing_part_waits_for_the_next_part_zero)
{
    const auto parts = split_chart_entry("1_1", std::string(k_chart_part_size + 1, 'b'));
    ChartReplica replica;
    replica.on_keys({"1_1"});
    CHECK(!replica.on_part(parts[1]));
    CHECK(replica.text("1_1") == nullptr);
    CHECK(!replica.on_part(parts[0]));
    CHECK(replica.on_part(parts[1]));
}

TEST(chart_map_text_quotes_keys_in_order)
{
    const std::string a = "(Day=1)";
    const std::string b = "(Day=2)";
    CHECK_EQ(chart_map_text({{"1_0", &a}, {"2_1", &b}}), std::string("((\"1_0\",(Day=1)),(\"2_1\",(Day=2)))"));
    CHECK_EQ(chart_map_text({}), std::string("()"));
    CHECK_EQ(chart_map_text({{"1_0", nullptr}}), std::string("()"));
}

TEST(chart_source_sends_changed_and_new_entries_after_the_baseline)
{
    ChartSource source;
    auto changes = source.scan(scan_of({{"1_0", 10.f}, {"1_1", 5.f}}));
    CHECK(changes.entries.empty() && !changes.keys_changed);
    changes = source.scan(scan_of({{"1_0", 10.f}, {"1_1", 5.f}}));
    CHECK(changes.entries.empty() && !changes.keys_changed);
    changes = source.scan(scan_of({{"1_0", 12.5f}, {"1_1", 5.f}, {"2_0", 1.f}}));
    CHECK_EQ(changes.entries, (std::vector<std::string>{"1_0", "2_0"}));
    CHECK(changes.keys_changed);
    CHECK_EQ(source.keys().size(), std::size_t{3});
    changes = source.scan(scan_of({{"1_1", 5.f}, {"2_0", 1.f}}));
    CHECK(changes.entries.empty() && changes.keys_changed);
}

TEST(chart_source_compares_totals_alone_while_the_keys_stay)
{
    ChartSource source;
    source.scan(scan_of({{"1_0", 10.f}, {"1_1", 5.f}, {"2_0", 1.f}}));
    auto changes = source.scan(scan_of({{"1_0", 10.f}, {"1_1", 6.f}, {"2_0", 1.f}}));
    CHECK_EQ(changes.entries, (std::vector<std::string>{"1_1"}));
    CHECK(!changes.keys_changed);
    // the new total is the base now
    changes = source.scan(scan_of({{"1_0", 10.f}, {"1_1", 6.f}, {"2_0", 1.f}}));
    CHECK(changes.entries.empty() && !changes.keys_changed);
    // the same entries in another order: the keys go out again, no entry does
    changes = source.scan(scan_of({{"2_0", 1.f}, {"1_0", 10.f}, {"1_1", 6.f}}));
    CHECK(changes.entries.empty() && changes.keys_changed);
    CHECK_EQ(source.keys(), (std::vector<std::string>{"2_0", "1_0", "1_1"}));
    changes = source.scan(scan_of({{"2_0", 1.f}, {"1_0", 11.f}, {"1_1", 6.f}}));
    CHECK_EQ(changes.entries, (std::vector<std::string>{"1_0"}));
    source.reset();
    changes = source.scan(scan_of({{"2_0", 3.f}}));
    CHECK(changes.entries.empty() && !changes.keys_changed);
}

TEST(chart_replica_plans_by_place_once_the_keys_match)
{
    ChartReplica replica;
    replica.on_keys({"1_0", "1_1", "2_0"});
    deliver(replica, "1_0", "(Day=1)");
    deliver(replica, "1_1", "(Day=1)");
    deliver(replica, "2_0", "(Day=2)");
    const ChartScan local = scan_of({{"1_0", 1.f}, {"1_1", 2.f}, {"2_0", 3.f}});
    auto plan = replica.plan(local);
    CHECK(!plan.rebuild);
    CHECK_EQ(plan.entries.size(), std::size_t{3});
    CHECK(replica.applied(plan, local));
    CHECK(replica.plan(local).empty());
    // only the entry whose total moved here is written again
    plan = replica.plan(scan_of({{"1_0", 1.f}, {"1_1", 2.5f}, {"2_0", 3.f}}));
    CHECK_EQ(plan.entries, (std::vector<std::string>{"1_1"}));
    // the same keys in another order are not the host's chart
    CHECK(replica.plan(scan_of({{"1_1", 2.f}, {"1_0", 1.f}, {"2_0", 3.f}})).rebuild);
}

TEST(chart_replica_writes_in_place_until_the_history_is_complete)
{
    ChartReplica replica;
    CHECK(replica.plan(scan_of({{"1_0", 1.f}})).empty());
    replica.on_keys({"1_0", "2_0"});
    deliver(replica, "2_0", "(Day=2)");
    // 2_0 isn't in the local chart yet, and 1_0 hasn't arrived: nothing to write, nothing removed
    const ChartScan local = scan_of({{"1_0", 1.f}, {"9_0", 4.f}});
    CHECK(replica.plan(local).empty());
    deliver(replica, "1_0", "(Day=1)");
    CHECK(replica.complete());
    const auto plan = replica.plan(local);
    CHECK(plan.rebuild);
    CHECK_EQ(replica.map_text(), std::string("((\"1_0\",(Day=1)),(\"2_0\",(Day=2)))"));
    CHECK(replica.applied(plan, scan_of({{"1_0", 3.f}, {"2_0", 7.f}})));
    CHECK(replica.plan(scan_of({{"1_0", 3.f}, {"2_0", 7.f}})).empty());
}

TEST(chart_replica_known_entry_goes_in_place_before_completion)
{
    ChartReplica replica;
    replica.on_keys({"1_0", "2_0"});
    deliver(replica, "1_0", "(Day=1)");
    const ChartScan local = scan_of({{"1_0", 1.f}});
    const auto plan = replica.plan(local);
    CHECK(!plan.rebuild);
    CHECK_EQ(plan.entries, (std::vector<std::string>{"1_0"}));
    CHECK(replica.applied(plan, scan_of({{"1_0", 2.f}})));
    CHECK(replica.plan(scan_of({{"1_0", 2.f}})).empty());
}

TEST(chart_replica_puts_back_what_the_local_game_changed)
{
    ChartReplica replica;
    replica.on_keys({"1_0"});
    deliver(replica, "1_0", "(Day=1)");
    auto plan = replica.plan(scan_of({{"1_0", 2.f}}));
    replica.applied(plan, scan_of({{"1_0", 2.f}}));
    plan = replica.plan(scan_of({{"1_0", 6.f}}));
    CHECK_EQ(plan.entries, (std::vector<std::string>{"1_0"}));
    replica.applied(plan, scan_of({{"1_0", 2.f}}));
    // a key the local game added makes the whole map the host's again
    CHECK(replica.plan(scan_of({{"1_0", 2.f}, {"1_1", 3.f}})).rebuild);
    // a new text from the host is written even when the total didn't move
    deliver(replica, "1_0", "(Day=1,TotalValue=2)");
    CHECK_EQ(replica.plan(scan_of({{"1_0", 2.f}})).entries.size(), std::size_t{1});
}

TEST(chart_replica_waits_after_a_rebuild_that_did_not_take)
{
    ChartReplica replica;
    replica.on_keys({"1_0"});
    deliver(replica, "1_0", "(Day=1)");
    const ChartScan wrong = scan_of({{"5_0", 1.f}});
    const auto plan = replica.plan(wrong);
    CHECK(plan.rebuild);
    CHECK(!replica.applied(plan, wrong));
    CHECK(replica.plan(wrong).empty());
    deliver(replica, "1_0", "(Day=1)");
    CHECK(replica.plan(wrong).rebuild);
}

TEST(chart_replica_drops_entries_the_host_no_longer_lists)
{
    ChartReplica replica;
    replica.on_keys({"1_0", "2_0"});
    deliver(replica, "1_0", "(Day=1)");
    deliver(replica, "2_0", "(Day=2)");
    replica.on_keys({"2_0"});
    CHECK(replica.text("1_0") == nullptr);
    CHECK(replica.complete());
    CHECK_EQ(replica.map_text(), std::string("((\"2_0\",(Day=2)))"));
}

TEST(chart_messages_reject_bad_keys_and_sizes)
{
    CHECK(valid_chart_key("12_0"));
    CHECK(!valid_chart_key(""));
    CHECK(!valid_chart_key("a\"b"));
    CHECK(!valid_chart_key("a,b"));
    CHECK(!valid_chart_key("a b"));
    CHECK(!valid_chart_key(std::string(k_max_chart_key + 1, '1')));
    EconomyDayMsg day{"1_0", 0, true, Bytes(k_chart_part_size, 'x')};
    CHECK(day.valid());
    day.text.push_back('x');
    CHECK(!day.valid());
    day.text.clear();
    day.part = k_max_chart_parts;
    CHECK(!day.valid());
    CHECK((EconomyDayKeysMsg{{"1_0", "1_1"}}.valid()));
    CHECK(!(EconomyDayKeysMsg{{"1_0", "1_0"}}.valid()));
    CHECK(!(EconomyDayKeysMsg{{"1_0", "(x)"}}.valid()));
}

TEST(chart_messages_round_trip)
{
    const EconomyDayMsg day{"7_1", 2, true, Bytes{'(', ')'}};
    const auto back = decode(encode(day));
    CHECK(back && std::holds_alternative<EconomyDayMsg>(*back));
    if (back)
    {
        const auto& m = std::get<EconomyDayMsg>(*back);
        CHECK(m.key == "7_1" && m.part == 2 && m.last && m.text == day.text);
    }
    const EconomyDayKeysMsg keys{{"1_0", "1_1", "2_0"}};
    const auto keys_back = decode(encode(keys));
    CHECK(keys_back && std::holds_alternative<EconomyDayKeysMsg>(*keys_back));
}
