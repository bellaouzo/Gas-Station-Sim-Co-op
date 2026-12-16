#include "Check.h"
#include "core/DumpText.h"
#include "core/HookTable.h"
#include "core/LogCategories.h"
#include "core/session/Actions.h"
#include "core/session/NetStats.h"
#include "core/sync/EntityTable.h"
#include "core/sync/StockReplica.h"
#include "SessionLoopback.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

using namespace gsscoop::core;
using namespace gsscoop::test;

namespace
{

class CountingTransport final : public StubTransport
{
  public:
    std::uint64_t send_failures() const override { return failures; }
    std::uint64_t failures{};
};

bool has_line(const std::vector<std::string>& lines, const std::string& line)
{
    return std::find(lines.begin(), lines.end(), line) != lines.end();
}

} // namespace

TEST(logging_switch_words_turn_everything_on_or_off)
{
    CHECK_EQ(parse_log_setting("on").mask, k_log_all);
    CHECK_EQ(parse_log_setting(" Yes ").mask, k_log_all);
    CHECK_EQ(parse_log_setting("all").mask, k_log_all);
    CHECK_EQ(parse_log_setting("off").mask, k_log_none);
    CHECK_EQ(parse_log_setting("").mask, k_log_none);
    CHECK(parse_log_setting("off").unknown.empty());
}

TEST(logging_list_picks_categories)
{
    const LogSetting s = parse_log_setting("shelves, Locks;warehouse");
    CHECK_EQ(s.mask, log_bit(LogCat::Shelves) | log_bit(LogCat::Locks) | log_bit(LogCat::Warehouse));
    CHECK(s.unknown.empty());
    CHECK_EQ(log_setting_text(s.mask), std::string("shelves,warehouse,locks"));
    CHECK_EQ(log_setting_text(k_log_all), std::string("all"));
    CHECK_EQ(log_setting_text(k_log_none), std::string("off"));

    const LogSetting bad = parse_log_setting("shelves,shelfs");
    CHECK_EQ(bad.mask, log_bit(LogCat::Shelves));
    CHECK(bad.unknown.size() == 1 && bad.unknown[0] == "shelfs");
}

TEST(logging_subsystems_map_to_categories)
{
    CHECK(log_cat_of("shelves") == LogCat::Shelves);
    CHECK(log_cat_of("session") == LogCat::Net);
    CHECK(log_cat_of("steam") == LogCat::Net);
    CHECK(log_cat_of("nozzle") == LogCat::Locks);
    CHECK(log_cat_of("bins") == LogCat::Maintenance);
    CHECK(log_cat_of("time") == LogCat::Money);
    CHECK(log_cat_of("workers") == LogCat::Customers);
    CHECK(log_cat_of("menu") == LogCat::General);
    for (int c = 0; c < static_cast<int>(LogCat::Count); ++c)
    {
        const auto cat = static_cast<LogCat>(c);
        CHECK(log_cat_of(log_cat_name(cat)) == cat);
        CHECK_EQ(parse_log_setting(log_cat_name(cat)).mask, log_bit(cat));
    }
}

TEST(netstats_counts_by_first_byte)
{
    NetStats stats;
    const Bytes delta{static_cast<std::uint8_t>(MsgType::ShelfDelta), 1, 2, 3};
    const Bytes stock{static_cast<std::uint8_t>(MsgType::ShelfStock), 1, 2, 3, 4, 5, 6, 7, 8, 9};
    stats.sent(delta);
    stats.sent(delta);
    stats.received(stock);
    stats.received(Bytes{}); // ignored
    CHECK_EQ(stats.total_out().packets, std::uint64_t{2});
    CHECK_EQ(stats.total_out().bytes, std::uint64_t{8});
    CHECK_EQ(stats.total_in().packets, std::uint64_t{1});
    CHECK_EQ(stats.total_in().bytes, std::uint64_t{10});
    const auto rows = stats.rows();
    CHECK_EQ(rows.size(), std::size_t{2});
    CHECK(rows.size() == 2 && rows[0].type == static_cast<std::uint8_t>(MsgType::ShelfStock)); // most bytes first
    CHECK(rows.size() == 2 && rows[1].out.packets == 2 && rows[1].in.packets == 0);
    stats.reset();
    CHECK(stats.rows().empty());
}

TEST(netstats_names_and_sizes)
{
    CHECK_EQ(msg_type_name(static_cast<std::uint8_t>(MsgType::WarehouseDelta)), std::string("WarehouseDelta"));
    CHECK_EQ(msg_type_name(static_cast<std::uint8_t>(MsgType::PiecesSynced)), std::string("PiecesSynced"));
    CHECK_EQ(msg_type_name(static_cast<std::uint8_t>(MsgType::StatAdded)), std::string("StatAdded"));
    CHECK_EQ(msg_type_name(255), std::string("type 255"));
    CHECK_EQ(msg_type_name(static_cast<std::uint8_t>(MsgType::WashPistol)), std::string("WashPistol"));
    CHECK_EQ(msg_type_name(static_cast<std::uint8_t>(MsgType::LoanState)), std::string("LoanState"));
    CHECK_EQ(msg_type_name(static_cast<std::uint8_t>(MsgType::FuelProgress)), std::string("FuelProgress"));
    CHECK_EQ(byte_text(512), std::string("512 B"));
    CHECK_EQ(byte_text(1536), std::string("1.5 KB"));
    CHECK_EQ(byte_text(3 * 1024 * 1024), std::string("3.0 MB"));
}

TEST(netstats_session_counts_both_directions)
{
    Loopback lb;
    const auto a = lb.connect("Alice");
    lb.host().session.broadcast(ShelfDeltaMsg{5, "/Game/Cola.Cola_C", -1});
    lb.pump();
    const NetStats& host = lb.host().session.stats();
    const NetStats& client = lb.client(a).session.stats();
    CHECK(host.total_out().packets > 0 && client.total_in().packets > 0);
    CHECK_EQ(host.total_out().bytes, client.total_in().bytes);
    CHECK_EQ(host.total_in().bytes, client.total_out().bytes);
    bool found = false;
    for (const auto& row : client.rows())
    {
        found = found || (row.type == static_cast<std::uint8_t>(MsgType::ShelfDelta) && row.in.packets == 1);
    }
    CHECK(found);
}

TEST(netstats_session_counts_failures_from_its_start)
{
    CountingTransport transport;
    transport.failures = 4; // from an earlier session on the same transport
    Session session(transport, SessionConfig{});
    CHECK_EQ(session.send_failures(), std::uint64_t{0});
    transport.failures = 7;
    CHECK_EQ(session.send_failures(), std::uint64_t{3});
}

TEST(dump_text_paths_counts_and_ids)
{
    CHECK_EQ(std::string(short_path("/Game/Items/Cola.Cola_C")), std::string("Cola_C"));
    CHECK_EQ(std::string(short_path("Cola")), std::string("Cola"));
    CHECK_EQ(counts_text({{"/Game/A.A_C", 3}, {"/Game/B.B_C", 0}}), std::string("A_C=3, B_C=0"));
    CHECK_EQ(counts_text({}), std::string("empty"));
    CHECK_EQ(id_list({7, 3, 12}), std::string("3, 7, 12"));
    CHECK_EQ(id_list({}), std::string(""));
}

TEST(dump_text_hooks_and_entities)
{
    HookTable hooks;
    const HookId a = hooks.add("/Script/GSS2.Shelf:AddProduct", "shelves");
    hooks.add("/Game/Thing.Thing_C:Event", "locks");
    hooks.resolved(a);
    const auto hook_text = hook_lines(hooks);
    CHECK_EQ(hook_text.size(), std::size_t{3});
    CHECK(has_line(hook_text, "hooks: 1 active, 1 pending, 0 unsupported"));
    CHECK(has_line(hook_text, "hook active [shelves] /Script/GSS2.Shelf:AddProduct"));
    CHECK(has_line(hook_text, "hook pending [locks] /Game/Thing.Thing_C:Event"));

    EntityTable table;
    table.put(1, EntityDesc{EntityKind::Path, "/Game/Map.Map:Shelf_1", {}});
    table.put(2, EntityDesc{EntityKind::Placed, "/Game/Shelf.Shelf_C", Vec3{100.f, 200.f, 0.f}});
    table.put(3, EntityDesc{EntityKind::Path, "/Game/Map.Map:Pump_1", {}});
    table.bind(1, 0x1000);
    table.bind(2, 0x2000);
    const auto entity_text = entity_lines(table, [](NetId id) { return id == 1; });
    CHECK(has_line(entity_text, "entities: 3, 2 bound, 1 unbound"));
    CHECK(has_line(entity_text, "entity 1 bound: /Game/Map.Map:Shelf_1"));
    CHECK(has_line(entity_text, "entity 2 bound, actor gone: placed /Game/Shelf.Shelf_C at (100, 200, 0)"));
    CHECK(has_line(entity_text, "entity 3 unbound: /Game/Map.Map:Pump_1"));
}

TEST(dump_text_stock_and_actions)
{
    StockReplica stock;
    stock.observe(4, {{"/Game/Cola.Cola_C", 5}});
    stock.set_stock(4, "/Game/Cola.Cola_C", 3, 0);
    stock.set_contents(9, {{"/Game/Chips.Chips_C", 2}});
    const auto lines = stock.describe("shelf");
    CHECK(has_line(lines, "shelf 4: Cola_C=5"));
    CHECK(has_line(lines, "shelf 4 waits for the host's counts: Cola_C=3"));
    CHECK(has_line(lines, "shelf 9 waits for the host's contents: Chips_C=2"));

    ActionClient actions;
    actions.request(3, 12, {}, 10.0);
    const auto pending = actions.describe(12.5);
    CHECK(pending.size() == 1 && pending[0] == "action request 1: action 3 on entity 12, unanswered for 2.5 s");
}
