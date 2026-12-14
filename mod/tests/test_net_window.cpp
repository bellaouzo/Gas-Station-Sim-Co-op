#include "Check.h"
#include "core/protocol/MsgType.h"
#include "core/session/NetWindow.h"

#include <cstdint>
#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

void send(NetStats& stats, MsgType type, std::size_t size, int count)
{
    std::vector<std::uint8_t> packet(size, 0);
    packet[0] = static_cast<std::uint8_t>(type);
    for (int i = 0; i < count; ++i)
    {
        stats.sent(packet);
    }
}

} // namespace

TEST(net_window_reports_rates_of_the_window_only)
{
    NetStats stats;
    NetWindow w;
    send(stats, MsgType::AiTransforms, 1000, 50); // before the window
    CHECK(!w.report(stats, 100.0).has_value());
    send(stats, MsgType::AiTransforms, 1024, 300);
    send(stats, MsgType::ToolPose, 60, 30);
    CHECK(!w.report(stats, 110.0).has_value());
    const auto line = w.report(stats, 130.0);
    CHECK(line.has_value());
    CHECK(line->find("net over 30 s: out 10.1 KB/s (11 packets/s)") != std::string::npos);
    CHECK(line->find("most out: AiTransforms 10.0 KB/s (10/s), ToolPose 60 B/s (1/s)") != std::string::npos);
    CHECK(!w.report(stats, 131.0).has_value()); // a new window
}

TEST(net_window_starts_over_with_a_new_session)
{
    NetStats stats;
    NetWindow w;
    send(stats, MsgType::ToolCarry, 100, 100);
    w.report(stats, 0.0);
    stats.reset();
    send(stats, MsgType::ToolCarry, 100, 3);
    CHECK(!w.report(stats, 40.0).has_value());
    send(stats, MsgType::ToolCarry, 100, 30);
    const auto line = w.report(stats, 70.0);
    CHECK(line.has_value());
    CHECK(line->find("ToolCarry 100 B/s (1/s)") != std::string::npos);
}
