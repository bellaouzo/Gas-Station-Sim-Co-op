#include "Check.h"
#include "core/tools/ClockJump.h"
#include "core/tools/Pins.h"
#include "core/tools/ToolLog.h"

#include <string>

using namespace gsscoop::core;

TEST(tool_amounts)
{
    CHECK_EQ(amount_count(GiveAmount::One, 500), 1);
    CHECK_EQ(amount_count(GiveAmount::Hundred, 5), 100);
    CHECK_EQ(amount_count(GiveAmount::Max, 500), 500);
    CHECK_EQ(amount_count(GiveAmount::Max, -3), 0);
    CHECK_EQ(std::string(amount_suffix(GiveAmount::Max)), std::string("max"));
    CHECK_EQ(std::string(amount_label(GiveAmount::Ten)), std::string("x10"));
}

TEST(tool_raised_level_stops_at_the_top)
{
    CHECK_EQ(raised_level(GiveAmount::One, 3, 6), 4);
    CHECK_EQ(raised_level(GiveAmount::Ten, 3, 6), 6);
    CHECK_EQ(raised_level(GiveAmount::Max, 0, 6), 6);
    CHECK_EQ(raised_level(GiveAmount::One, 6, 6), 6);
    CHECK_EQ(raised_level(GiveAmount::One, 7, 6), 7);
}

TEST(tool_raise_outcome_needs_maps_for_a_first_build)
{
    const auto built = raise_outcome("Car Wash", 0, 5, 5, 5);
    CHECK(built.ok);
    CHECK_EQ(built.text, std::string("Car Wash raised to level 5 of 5; loaded 5 maps"));
    CHECK_EQ(raise_outcome("Car Wash", 0, 1, 5, 1).text, std::string("Car Wash raised to level 1 of 5; loaded 1 map"));
    CHECK(!raise_outcome("Car Wash", 0, 5, 5, 0).ok);
    CHECK(raise_outcome("Car Wash", 2, 3, 5, 0).ok);
}

TEST(tool_log_undoes_once_and_keeps_the_newest)
{
    ToolLog log;
    const auto plain = log.add("13:50", "Started a sandstorm");
    const auto money = log.add("14:01", "Added $10,000", UndoStep{UndoStep::Kind::Money, 10000.0, {}});
    auto entries = log.entries();
    CHECK_EQ(entries.size(), std::size_t{2});
    CHECK_EQ(entries[0].id, money);
    CHECK(entries[0].can_undo);
    CHECK(!entries[1].can_undo);
    CHECK(!log.take_undo(plain));
    const auto step = log.take_undo(money);
    CHECK(step.has_value());
    CHECK_NEAR(step->amount, 10000.0, 0.001);
    CHECK(!log.take_undo(money));
    CHECK(log.entries()[0].undone);
    for (int i = 0; i < 60; ++i)
    {
        log.add("15:00", "x");
    }
    CHECK_EQ(log.entries().size(), ToolLog::k_max_entries);
    CHECK(!log.take_undo(money));
}

TEST(tool_pins_round_trip)
{
    Pins pins = Pins::from_text("item:a\r\n\nquick:money\nitem:a\n");
    CHECK_EQ(pins.ids().size(), std::size_t{2});
    pins.toggle("fuel:fill");
    pins.toggle("item:a");
    CHECK(!pins.has("item:a"));
    CHECK(pins.has("fuel:fill"));
    const Pins again = Pins::from_text(pins.to_text());
    CHECK_EQ(again.ids(), pins.ids());
    CHECK_EQ(again.ids()[0], std::string("quick:money"));
}

TEST(tool_clock_jumps)
{
    const GameTime late{12, 22, 30, 1350.f, 2250.f, 2251.f};
    const auto morning = shifted(late, minutes_until(late, k_morning_hour));
    CHECK_EQ(morning.days, 13);
    CHECK_EQ(morning.hours, 6);
    CHECK_EQ(morning.minutes, 0);
    CHECK_NEAR(morning.time_of_day, 360.0, 0.01);
    CHECK_NEAR(morning.sky, 600.0, 0.01);
    CHECK_NEAR(morning.sky_internal, 601.0, 0.01);

    const GameTime early{3, 4, 15, 255.f, 425.f, 425.f};
    CHECK_EQ(minutes_until(early, 6), 105);
    CHECK_EQ(minutes_until(GameTime{3, 6, 0, 360.f, 600.f, 600.f}, 6), 24 * 60);
    const auto later = shifted(early, 50 * 60);
    CHECK_EQ(later.days, 5);
    CHECK_EQ(later.hours, 6);
    CHECK_EQ(clock_text(later), std::string("Day 5, 06:15"));
    CHECK_EQ(shifted(early, -5).hours, 4);
}
