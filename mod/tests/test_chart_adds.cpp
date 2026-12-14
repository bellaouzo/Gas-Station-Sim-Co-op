#include "Check.h"
#include "core/ExportText.h"
#include "core/protocol/Protocol.h"
#include "core/sync/ChartAdds.h"

#include <format>
#include <string>
#include <variant>

using namespace gsscoop::core;

namespace
{

struct Item
{
    std::string key;
    int amount;
    float value;
};

std::string item_text(const Item& i)
{
    return std::format("(\"{0}\", (ItemName=NSLOCTEXT(\"Items\", \"{0}\", \"{0}, salted\"),TotalAmount={1},"
                       "TotalValue={2:.6f},DataTableAssetName=\"{0}\"))",
                       i.key, i.amount, i.value);
}

// One day's revenue entry as the game exports it: products by item, plus the grouped row.
std::string entry(std::vector<Item> items, float grouped = 0.f)
{
    float total = grouped;
    int amount = 0;
    std::string list;
    for (const Item& i : items)
    {
        total += i.value;
        amount += i.amount;
        list += (list.empty() ? "" : ",") + item_text(i);
    }
    return std::format(
        "(Day=12,YieldType=REVENUE,DailyOperations=((PRODUCTS, (YieldType=REVENUE,DetailedYieldType="
        "PRODUCTS,Value={0:.6f},Amount={1}.000000,TypesInfo=((SNACKS, (TypeCategory=SNACKS,Value={0:.6f},"
        "Amount={1}.000000,KeyName=NSLOCTEXT(\"Eco\", \"Snacks\", \"Snacks\"),ItemsInfo=({2})))),"
        "GrouppedTypeInfos=((TypeCategory=None,Value={3:.6f},Amount=0.000000,KeyName=INVTEXT(\"Sales\"),"
        "ItemsInfo=()))))),TotalValue={0:.6f})",
        total, amount, list, grouped);
}

const TextNode* products(const TextNode& entry)
{
    const TextNode* ops = entry.field("DailyOperations");
    return ops && !ops->items.empty() && ops->items[0].is_pair() ? &ops->items[0].items[1] : nullptr;
}

const TextNode* item(const TextNode& entry, const std::string& key)
{
    const TextNode* ops = products(entry);
    const TextNode* types = ops ? ops->field("TypesInfo") : nullptr;
    if (!types || types->items.empty())
    {
        return nullptr;
    }
    const TextNode* items = types->items[0].items[1].field("ItemsInfo");
    if (!items)
    {
        return nullptr;
    }
    for (const TextNode& pair : items->items)
    {
        if (pair.items[0].atom == "\"" + key + "\"")
        {
            return &pair.items[1];
        }
    }
    return nullptr;
}

std::string atom(const TextNode* node, const char* field)
{
    const TextNode* f = node ? node->field(field) : nullptr;
    return f ? f->atom : std::string("<none>");
}

ChartScan scan_of(std::vector<ChartKey> keys)
{
    return keys;
}

} // namespace

TEST(chart_delta_of_an_unchanged_entry_is_empty)
{
    const std::string e = entry({{"Chips", 2, 5.f}});
    const auto d = chart_delta(e, e);
    CHECK(d.ok && d.text.empty());
}

TEST(chart_client_sale_lands_on_top_of_the_hosts_own)
{
    // the client held the host's entry; then each sold something on its own machine
    const std::string base = entry({{"Chips", 2, 5.f}});
    const std::string client = entry({{"Chips", 3, 7.5f}});
    const std::string host = entry({{"Chips", 4, 10.f}, {"Cola", 1, 3.f}});
    const auto d = chart_delta(base, client);
    CHECK(d.ok && !d.text.empty());
    CHECK(d.total > 2.49 && d.total < 2.51);
    const auto sum = chart_add(host, d.text);
    CHECK(sum.has_value());
    const auto merged = sum ? parse_export_text(sum->text) : std::nullopt;
    CHECK(merged.has_value());
    if (!merged)
    {
        return;
    }
    CHECK_EQ(atom(&*merged, "TotalValue"), std::string("15.500000"));
    CHECK_EQ(atom(item(*merged, "Chips"), "TotalAmount"), std::string("5"));
    CHECK_EQ(atom(item(*merged, "Chips"), "TotalValue"), std::string("12.500000"));
    CHECK_EQ(atom(item(*merged, "Cola"), "TotalValue"), std::string("3.000000"));
    CHECK_EQ(atom(products(*merged), "Amount"), std::string("6.000000"));
    CHECK_EQ(atom(&*merged, "Day"), std::string("12"));
    CHECK_EQ(atom(item(*merged, "Chips"), "ItemName"),
             std::string("NSLOCTEXT(\"Items\", \"Chips\", \"Chips, salted\")"));
}

TEST(chart_item_new_on_the_client_is_added_to_the_host)
{
    const std::string base = entry({{"Chips", 1, 2.f}});
    const std::string client = entry({{"Chips", 1, 2.f}, {"Gum", 2, 1.f}});
    const auto d = chart_delta(base, client);
    CHECK(d.ok && d.text.find("Chips") == std::string::npos && d.text.find("Gum") != std::string::npos);
    const auto sum = chart_add(base, d.text);
    CHECK(sum && parse_export_text(sum->text) && parse_export_text(client));
    if (sum)
    {
        const auto merged = parse_export_text(sum->text);
        CHECK(merged && atom(item(*merged, "Gum"), "TotalAmount") == "2");
        CHECK(merged && atom(&*merged, "TotalValue") == "3.000000");
    }
}

TEST(chart_entry_new_on_the_client_is_sent_whole)
{
    const std::string client = entry({{"Chips", 1, 2.f}}, 4.f);
    const auto d = chart_delta("", client);
    CHECK(d.ok && d.total > 5.99 && d.total < 6.01);
    const auto sum = chart_add("", d.text);
    CHECK(sum && sum->text == d.text);
    const auto grouped = sum ? parse_export_text(sum->text) : std::nullopt;
    const TextNode* groups = grouped ? products(*grouped)->field("GrouppedTypeInfos") : nullptr;
    CHECK(groups && groups->items.size() == 1 && atom(&groups->items[0], "Value") == "4.000000");
}

TEST(chart_grouped_rows_merge_by_their_names)
{
    const std::string base = entry({}, 1.f);
    const std::string client = entry({}, 3.f);
    const auto d = chart_delta(base, client);
    const auto sum = chart_add(entry({}, 10.f), d.text);
    const auto merged = sum ? parse_export_text(sum->text) : std::nullopt;
    const TextNode* groups = merged ? products(*merged)->field("GrouppedTypeInfos") : nullptr;
    CHECK(groups && groups->items.size() == 1 && atom(&groups->items[0], "Value") == "12.000000");
}

TEST(chart_bad_sums_are_refused)
{
    CHECK(!chart_delta("", "(TotalValue=lots)").ok);
    CHECK(!chart_delta("(TotalValue=1.0", "(TotalValue=2.0)").ok);
    CHECK(!chart_add("(TotalValue=1.000000)", "(TotalValue=20000000.000000)"));
    CHECK(!chart_add("(TotalValue=1.000000)", "(TotalValue=nan)"));
    CHECK(!chart_add("(TotalValue=1.000000)", "((A, B))"));
    CHECK(!chart_add("(TotalValue=x)", "(TotalValue=1.000000)"));
    const auto ok = chart_add("(Day=1,TotalValue=1.000000)", "(Day=1,TotalValue=-0.500000)");
    CHECK(ok && ok->text == "(Day=1,TotalValue=0.500000)");
}

TEST(chart_map_append_adds_one_entry)
{
    CHECK_EQ(chart_map_append("", "3_0", "(T=1)"), std::string("((\"3_0\",(T=1)))"));
    CHECK_EQ(chart_map_append("()", "3_0", "(T=1)"), std::string("((\"3_0\",(T=1)))"));
    CHECK_EQ(chart_map_append("((\"2_0\", (T=2)))", "3_0", "(T=1)"), std::string("((\"2_0\", (T=2)),(\"3_0\",(T=1)))"));
}

TEST(chart_forward_sends_each_change_once_and_not_the_hosts)
{
    ChartForward fwd;
    const std::string host = entry({{"Chips", 1, 2.f}});
    fwd.based("12_0", host, 2.f);
    // the host's text written in: nothing of the client's
    CHECK(fwd.moved(scan_of({{"12_0", 2.f}})).empty());
    // a new day here only, and a sale on the known one
    const auto moved = fwd.moved(scan_of({{"12_0", 4.f}, {"13_0", 1.f}}));
    CHECK(moved == (std::vector<std::string>{"12_0", "13_0"}));
    const std::string local = entry({{"Chips", 2, 4.f}});
    const auto d = chart_delta(*fwd.base("12_0"), local);
    CHECK(d.ok && d.total > 1.99 && d.total < 2.01);
    fwd.based("12_0", local, 4.f);
    fwd.based("13_0", "(TotalValue=1.000000)", 1.f);
    CHECK(fwd.moved(scan_of({{"12_0", 4.f}, {"13_0", 1.f}})).empty());
    // the host's merged text comes back: same total, new base, still nothing to send
    fwd.based("12_0", entry({{"Chips", 2, 4.f}}), 4.f);
    CHECK(chart_delta(*fwd.base("12_0"), local).text.empty());
    fwd.prune(scan_of({{"12_0", 4.f}}));
    CHECK(fwd.size() == 1 && fwd.base("13_0") == nullptr);
}

TEST(chart_replica_keeps_an_entry_the_client_added_to)
{
    ChartReplica replica;
    replica.on_keys({"12_0"});
    for (const auto& part : split_chart_entry("12_0", "(TotalValue=1.000000)"))
    {
        replica.on_part(part);
    }
    auto plan = replica.plan(scan_of({{"12_0", 1.f}}));
    replica.applied(plan, scan_of({{"12_0", 1.f}}));
    replica.accept_local("12_0", 3.f);
    CHECK(replica.plan(scan_of({{"12_0", 3.f}})).empty());
    for (const auto& part : split_chart_entry("12_0", "(TotalValue=3.000000)"))
    {
        replica.on_part(part);
    }
    plan = replica.plan(scan_of({{"12_0", 3.f}}));
    CHECK(plan.entries == std::vector<std::string>{"12_0"});
}

TEST(chart_add_inbox_joins_parts_per_player)
{
    ChartAddInbox inbox;
    const auto parts = split_chart_add("12_0", std::string(k_chart_part_size + 5, 'x'));
    CHECK_EQ(parts.size(), std::size_t{2});
    CHECK(!inbox.on_part(2, parts[0]));
    CHECK(!inbox.on_part(3, parts[1])); // player 3 never sent part 0
    const auto done = inbox.on_part(2, parts[1]);
    CHECK(done && done->key == "12_0" && done->text.size() == k_chart_part_size + 5);
    CHECK(!inbox.on_part(3, parts[1]));
    CHECK(!inbox.on_part(3, parts[0]));
    inbox.drop(3);
    CHECK_EQ(inbox.pending(), std::size_t{0});
    CHECK(!inbox.on_part(3, parts[1]));
}

TEST(chart_add_message_round_trips)
{
    const EconomyAddMsg add{"12_1", 1, true, Bytes{'(', ')'}};
    CHECK(add.valid());
    CHECK(direction_of<EconomyAddMsg>() == Direction::ToHost);
    CHECK(!(EconomyAddMsg{"a,b", 0, true, {}}.valid()));
    CHECK(!(EconomyAddMsg{"1_0", k_max_chart_parts, true, {}}.valid()));
    const auto back = decode(encode(add));
    CHECK(back && std::holds_alternative<EconomyAddMsg>(*back));
    if (back)
    {
        const auto& m = std::get<EconomyAddMsg>(*back);
        CHECK(m.key == "12_1" && m.part == 1 && m.last && m.text == add.text);
    }
}
