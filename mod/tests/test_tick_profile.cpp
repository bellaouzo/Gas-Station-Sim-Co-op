#include "Check.h"
#include "core/TickProfile.h"

using gsscoop::core::TickProfile;

TEST(tick_profile_reports_slow_frames_with_the_part_that_took_longest)
{
    TickProfile p;
    const auto litter = p.add_part("LitterShare");
    const auto shelves = p.add_part("ShelfShare");
    p.add(litter, 0.0005);
    CHECK(!p.end_frame(1.0).has_value());

    p.add(litter, 0.006);
    p.add(shelves, 0.001);
    const auto line = p.end_frame(2.0);
    CHECK(line.has_value());
    CHECK(line->find("1 frame(s)") != std::string::npos);
    CHECK(line->find("7.0 ms") != std::string::npos);
    CHECK(line->find("LitterShare") != std::string::npos);
}

TEST(tick_profile_reports_at_most_once_per_interval)
{
    TickProfile p;
    const auto part = p.add_part("a");
    p.add(part, 0.01);
    CHECK(p.end_frame(0.0).has_value());
    p.add(part, 0.01);
    CHECK(!p.end_frame(1.0).has_value());
    p.add(part, 0.02);
    CHECK(!p.end_frame(2.0).has_value());
    const auto line = p.end_frame(TickProfile::k_report_interval + 1.0);
    CHECK(line.has_value());
    CHECK(line->find("2 frame(s)") != std::string::npos);
    CHECK(line->find("20.0 ms") != std::string::npos);
}

TEST(tick_profile_lines_list_parts_by_time_and_skip_idle_ones)
{
    TickProfile p;
    const auto a = p.add_part("a");
    p.add_part("idle");
    const auto b = p.add_part("b");
    CHECK(p.lines().empty());
    p.add(a, 0.001);
    p.add(b, 0.003);
    p.end_frame(0.0);
    const auto lines = p.lines();
    CHECK_EQ(lines.size(), std::size_t{3});
    CHECK(lines[0].find("1 frames") != std::string::npos);
    CHECK(lines[1].find("frame time b:") != std::string::npos);
    CHECK(lines[2].find("frame time a:") != std::string::npos);
    p.reset();
    CHECK(p.lines().empty());
}

TEST(tick_profile_slow_line_shows_the_worst_part_note)
{
    TickProfile p;
    const auto hooks = p.add_part("hook callbacks");
    const auto other = p.add_part("other");
    p.add(hooks, 0.03);
    p.note(hooks, "29.0 ms in ui Hud:Draw");
    p.note(other, "unused");
    const auto line = p.end_frame(0.0);
    CHECK(line.has_value());
    CHECK(line->find("in hook callbacks (29.0 ms in ui Hud:Draw)") != std::string::npos);
    p.add(hooks, 0.05);
    p.end_frame(1.0);
    const auto later = p.end_frame(TickProfile::k_report_interval + 1.0);
    CHECK(later.has_value());
    CHECK(later->find("in hook callbacks") != std::string::npos);
    CHECK(later->find("Hud:Draw") == std::string::npos);
}

TEST(tick_profile_slow_line_names_the_three_costliest_parts)
{
    TickProfile p;
    const auto a = p.add_part("a");
    const auto b = p.add_part("b");
    const auto c = p.add_part("c");
    const auto d = p.add_part("d");
    p.add(a, 0.002);
    p.add(b, 0.010);
    p.add(c, 0.001);
    p.add(d, 0.005);
    p.note(d, "4.0 ms in WorldChunk");
    const auto line = p.end_frame(0.0);
    CHECK(line.has_value());
    CHECK(line->find("the worst 18.0 ms, 10.0 in b, 5.0 in d (4.0 ms in WorldChunk), 2.0 in a") != std::string::npos);
    CHECK(line->find("in c") == std::string::npos);
}

TEST(tick_profile_slow_line_leaves_out_parts_that_took_no_time)
{
    TickProfile p;
    const auto a = p.add_part("a");
    const auto b = p.add_part("b");
    p.add(a, 0.006);
    p.add(b, 0.00001);
    const auto line = p.end_frame(0.0);
    CHECK(line.has_value());
    CHECK(line->find("6.0 in a") != std::string::npos);
    CHECK(line->find("in b") == std::string::npos);
}
