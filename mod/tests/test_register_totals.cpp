#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/RegisterTotalsSync.h"

#include <limits>
#include <map>

using namespace gsscoop::core;

TEST(register_totals_host_sends_each_change_once)
{
    RegisterTotalsSync s;
    std::map<NetId, RegisterCounts> now{{3, {27, 0, 0, {}}}};
    CHECK_EQ(s.changed(now).size(), std::size_t{1});
    CHECK(s.changed(now).empty());
    now[3].scanned = 8;
    now[3].times = {1.5f, 2.5f};
    const auto sent = s.changed(now);
    CHECK_EQ(sent.size(), std::size_t{1});
    CHECK_EQ(sent[0].checkouts, 2u);
    CHECK_EQ(sent[0].average, 2.f);
}

TEST(register_totals_client_reports_what_its_game_added)
{
    RegisterTotalsSync s;
    CHECK(!s.observe(3, {8, 0, 0, {}}, 0.0)); // no host totals yet: baseline only
    s.on_host(RegisterTotalsMsg{3, 27, 0, 0, 0, 0.f});
    CHECK(!s.observe(3, {8, 0, 0, {}}, 0.2));
    const auto counted = s.observe(3, {8, 7, 1, {1.25f}}, 0.4);
    CHECK(counted.has_value());
    CHECK_EQ(counted->products, 0);
    CHECK_EQ(counted->scanned, 7);
    CHECK_EQ(counted->failed, 1);
    CHECK_EQ(counted->times.size(), std::size_t{1});
    CHECK(!s.observe(3, {8, 7, 1, {1.25f}}, 0.6));
}

TEST(register_totals_client_takes_the_host_totals_after_holding)
{
    RegisterTotalsSync s;
    s.on_host(RegisterTotalsMsg{3, 27, 0, 0, 0, 0.f});
    const RegisterCounts first{8, 0, 0, {}};
    s.observe(3, first, 0.0);
    CHECK(s.due(3, first, 0.0, 1.0).has_value()); // nothing changed here: take the host's at once
    const RegisterCounts scanned{8, 7, 0, {1.f}};
    CHECK(s.observe(3, scanned, 1.0).has_value());
    CHECK(!s.due(3, scanned, 1.5, 1.0));
    s.on_host(RegisterTotalsMsg{3, 27, 7, 0, 1, 1.f});
    const auto host = s.due(3, scanned, 2.5, 1.0);
    CHECK(host.has_value());
    CHECK_EQ(host->products, 27);
    s.applied(3, RegisterCounts{27, 7, 0, {1.f}});
    CHECK(!s.observe(3, RegisterCounts{27, 7, 0, {1.f}}, 2.7));
    CHECK(!s.due(3, RegisterCounts{27, 7, 0, {1.f}}, 2.7, 1.0));
}

TEST(register_totals_drop_is_a_new_baseline_not_a_report)
{
    RegisterTotalsSync s;
    s.on_host(RegisterTotalsMsg{3, 10, 5, 0, 1, 1.f});
    s.observe(3, {10, 5, 0, {1.f}}, 0.0);
    CHECK(!s.observe(3, {0, 0, 0, {}}, 0.2));
    CHECK(s.observe(3, {0, 2, 0, {}}, 0.4).has_value());
}

TEST(register_totals_host_adds_a_report)
{
    const RegisterCounts next = add_counted({27, 0, 0, {2.f}}, RegisterCountedMsg{3, 0, 7, 1, {1.f, 3.f}});
    CHECK_EQ(next.products, 27);
    CHECK_EQ(next.scanned, 7);
    CHECK_EQ(next.failed, 1);
    CHECK_EQ(next.times.size(), std::size_t{3});
    CHECK_EQ(totals_of(3, next).average, 2.f);
}

TEST(register_totals_messages_reject_bad_values)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK((RegisterTotalsMsg{3, 27, 20, 1, 4, 1.5f}.valid()));
    CHECK(!(RegisterTotalsMsg{0, 27, 20, 1, 4, 1.5f}.valid()));
    CHECK(!(RegisterTotalsMsg{3, -1, 20, 1, 4, 1.5f}.valid()));
    CHECK(!(RegisterTotalsMsg{3, 27, 20, 1, 4, nan}.valid()));
    CHECK(!(RegisterCountedMsg{3, 0, 0, 0, {}}.valid()));
    CHECK(!(RegisterCountedMsg{3, 0, -1, 0, {}}.valid()));
    CHECK(!(RegisterCountedMsg{3, 0, 1, 0, {-2.f}}.valid()));
    CHECK((RegisterCountedMsg{3, 0, 0, 0, {1.f}}.valid()));
    CHECK(direction_of<RegisterTotalsMsg>() == Direction::ToClient);
    CHECK(direction_of<RegisterCountedMsg>() == Direction::ToHost);
}
