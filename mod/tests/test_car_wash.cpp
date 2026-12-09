#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/CarWashSync.h"

#include <limits>

using namespace gsscoop::core;

TEST(car_wash_host_sends_pressure_changes_once)
{
    CarWashSync s;
    CHECK(s.pressure_changed({100.f, 100.f}).has_value());
    CHECK(!s.pressure_changed({100.f, 100.f}).has_value());
    CHECK(!s.pressure_changed({100.001f, 100.f}).has_value()); // below a step
    CHECK(s.pressure_changed({90.f, 100.f}).has_value());
    CHECK(s.pressure_changed({90.f, 80.f}).has_value()); // the maximum alone is a change
    s.resend();
    CHECK(s.pressure_changed({90.f, 80.f}).has_value());
}

TEST(car_wash_host_sends_bays_on_car_flags_and_progress_steps)
{
    CarWashSync s;
    CHECK(s.bay_changed(7, {k_no_entity, 0, 0}).has_value());
    CHECK(!s.bay_changed(7, {k_no_entity, 0, 0}).has_value());
    CHECK(s.bay_changed(7, {12, 0, 0}).has_value());
    CHECK(!s.bay_changed(7, {12, 0, 3}).has_value());
    CHECK(s.bay_changed(7, {12, 0, 5}).has_value());
    CHECK(!s.bay_changed(7, {12, 0, 8}).has_value());
    CHECK(s.bay_changed(7, {12, 0, 100}).has_value()); // reaching full always counts
    CHECK(s.bay_changed(7, {12, k_wash_done, 100}).has_value());
    CHECK(s.bay_changed(8, {k_no_entity, 0, 0}).has_value()); // another station
}

TEST(car_wash_host_finishes_a_car_once)
{
    CarWashSync s;
    CHECK(!s.finished(12));
    CHECK(s.finish(12));
    CHECK(s.finished(12));
    CHECK(!s.finish(12));
    CHECK(!s.finish(k_no_entity));
    s.reset();
    CHECK(!s.finished(12));
}

TEST(car_wash_percent_and_seconds)
{
    // dirt left, dirt at the start, the share of it left at the finish
    CHECK_EQ(wash_percent(0.8f, 0.8f, 0.5f), std::uint8_t{0});
    CHECK_EQ(wash_percent(0.6f, 0.8f, 0.5f), std::uint8_t{50});
    CHECK_EQ(wash_percent(0.44f, 0.8f, 0.5f), std::uint8_t{90});
    CHECK_EQ(wash_percent(0.4f, 0.8f, 0.5f), std::uint8_t{100});
    CHECK_EQ(wash_percent(0.1f, 0.8f, 0.5f), std::uint8_t{100});
    CHECK_EQ(wash_percent(0.9f, 0.8f, 0.5f), std::uint8_t{0});
    CHECK_EQ(wash_percent(0.4f, 0.f, 0.5f), std::uint8_t{0});
    CHECK_EQ(wash_percent(0.4f, 0.8f, 0.f), std::uint8_t{0});
    CHECK_EQ(wash_percent(std::numeric_limits<float>::quiet_NaN(), 1.f, 0.5f), std::uint8_t{0});
    const auto s = wash_seconds(3.f, 1.5f);
    CHECK(s.has_value() && *s == 2.f);
    CHECK(!wash_seconds(3.f, 0.f).has_value());
    CHECK(!wash_seconds(0.f, 1.f).has_value());
}

TEST(car_wash_client_reports_use_and_holds_its_gauge)
{
    CarWashSync s;
    CHECK(!s.used(0.f, 0.0).has_value());
    CHECK(!s.used(0.001f, 0.0).has_value());
    s.on_host({100.f, 100.f});
    // Nothing used yet: the host's value is taken at once.
    const auto first = s.due({80.f, 100.f}, 0.1, 1.0);
    CHECK(first.has_value() && first->pressure == 100.f);
    const auto u = s.used(2.5f, 1.0);
    CHECK(u.has_value() && *u == 2.5f);
    // Washing here: an older host value must not pull the gauge back.
    CHECK(!s.due({97.f, 100.f}, 1.5, 1.0).has_value());
    CHECK(s.due({97.f, 100.f}, 2.1, 1.0).has_value());
    s.on_host({97.f, 100.f});
    CHECK(!s.due({97.f, 100.f}, 2.3, 1.0).has_value());
}

TEST(car_wash_client_reports_a_clean_hand_wash_once)
{
    CarWashSync s;
    const WashBay hand{12, 0, 40};
    CHECK(!s.report_clean(hand, 99));
    CHECK(s.report_clean(hand, 100));
    CHECK(!s.report_clean(hand, 100));
    CHECK(!s.report_clean({13, k_wash_automatic, 0}, 100));
    CHECK(!s.report_clean({14, k_wash_done, 100}, 100));
    CHECK(!s.report_clean({k_no_entity, 0, 0}, 100));
}

TEST(car_wash_client_starts_the_machine_once_per_car)
{
    CarWashSync s;
    CHECK(!s.start_machine({12, 0, 0}));
    CHECK(s.start_machine({12, k_wash_automatic, 0}));
    CHECK(!s.start_machine({12, k_wash_automatic, 0}));
    CHECK(!s.start_machine({13, k_wash_automatic | k_wash_done, 100}));
    CHECK(s.start_machine({14, k_wash_automatic, 0}));
}

TEST(car_wash_messages_reject_bad_values)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK((CarWashStateMsg{50.f, 100.f}.valid()));
    CHECK(!(CarWashStateMsg{-1.f, 100.f}.valid()));
    CHECK(!(CarWashStateMsg{nan, 100.f}.valid()));
    CHECK(!(CarWashStateMsg{50.f, 2'000'000.f}.valid()));
    CHECK((CarWashUsedMsg{1.f, 0.f}.valid()));
    CHECK((CarWashUsedMsg{0.f, 1.f}.valid()));
    CHECK(!(CarWashUsedMsg{0.f, 0.f}.valid()));
    CHECK(!(CarWashUsedMsg{-1.f, 0.f}.valid()));
    CHECK(!(CarWashUsedMsg{nan, 0.f}.valid()));
    CHECK((CarWashCarMsg{{1.f, 2.f, 3.f}, 12, k_wash_automatic, 50}.valid()));
    CHECK((CarWashCarMsg{{1.f, 2.f, 3.f}, k_no_entity, 0, 0}.valid()));
    CHECK(!(CarWashCarMsg{{1.f, 2.f, 3.f}, 12, 4, 0}.valid()));
    CHECK(!(CarWashCarMsg{{1.f, 2.f, 3.f}, 12, 0, 101}.valid()));
    CHECK(!(CarWashCarMsg{{nan, 2.f, 3.f}, 12, 0, 0}.valid()));
}

TEST(car_wash_messages_round_trip_and_go_the_right_way)
{
    const Message used{CarWashUsedMsg{2.5f, 1.f}};
    const auto back = decode(encode(used));
    CHECK(back.has_value() && std::holds_alternative<CarWashUsedMsg>(*back));
    CHECK(std::get<CarWashUsedMsg>(*back).used == 2.5f);
    CHECK(direction_of(used) == Direction::ToHost);
    CHECK(direction_of(Message{CarWashStateMsg{1.f, 2.f}}) == Direction::ToClient);
    CHECK(direction_of(Message{CarWashCarMsg{{0.f, 0.f, 0.f}, 3, 0, 0}}) == Direction::ToClient);
    CHECK(direction_of(Message{CarWashProgressMsg{3, 40}}) == Direction::ToHost);
    CHECK((CarWashProgressMsg{3, 40}.valid()));
    CHECK(!(CarWashProgressMsg{3, 0}.valid()));
    CHECK(!(CarWashProgressMsg{3, 101}.valid()));
    CHECK(!(CarWashProgressMsg{k_no_entity, 40}.valid()));
}

TEST(car_wash_client_progress_goes_in_steps_ahead_of_the_host)
{
    CarWashSync s;
    CHECK(!s.progress_to_send({k_no_entity, 0, 0}, 20).has_value());
    CHECK(!s.progress_to_send({12, k_wash_automatic, 0}, 20).has_value());
    CHECK(!s.progress_to_send({12, k_wash_done, 100}, 100).has_value());
    CHECK(!s.progress_to_send({12, 0, 0}, 3).has_value());
    CHECK(s.progress_to_send({12, 0, 0}, 7) == std::optional<std::uint8_t>{7});
    CHECK(!s.progress_to_send({12, 0, 0}, 10).has_value());
    CHECK(s.progress_to_send({12, 0, 5}, 12) == std::optional<std::uint8_t>{12});
    CHECK(!s.progress_to_send({12, 0, 30}, 20).has_value());
    CHECK(s.progress_to_send({12, 0, 30}, 98) == std::optional<std::uint8_t>{98});
    CHECK(s.progress_to_send({12, 0, 30}, 100) == std::optional<std::uint8_t>{100});
    CHECK(!s.progress_to_send({12, 0, 30}, 100).has_value());
    s.reset();
    CHECK(s.progress_to_send({12, 0, 0}, 5) == std::optional<std::uint8_t>{5});
}

TEST(car_wash_texture_share_follows_the_target)
{
    CHECK(texture_percent(100, 0.5f) == 50);
    CHECK(texture_percent(40, 0.45f) == 22);
    CHECK(texture_percent(40, 0.f) == 40);
    CHECK(texture_percent(40, 1.f) == 40);
    CHECK(texture_percent(200, 0.5f) == 50);
}

TEST(car_wash_bay_text_for_logs)
{
    CHECK(wash_bay_text({k_no_entity, 0, 0}) == "empty");
    CHECK(wash_bay_text({12, 0, 40}) == "car 12, hand wash, 40%");
    CHECK(wash_bay_text({12, k_wash_automatic | k_wash_done, 100}) == "car 12, automatic wash, 100%, done");
    CHECK(squared_distance({0.f, 3.f, 0.f}, {4.f, 0.f, 0.f}) == 25.f);
}

TEST(car_wash_strokes_cover_the_texture_in_steps)
{
    CHECK(wash_strokes(0, 0).empty());
    CHECK(wash_strokes(50, 20).empty());
    CHECK(wash_strokes(0, 100).size() == static_cast<std::size_t>(k_wash_grid_points));
    CHECK(wash_strokes(0, 255).size() == static_cast<std::size_t>(k_wash_grid_points));
    const auto first = wash_strokes(0, 40);
    const auto rest = wash_strokes(40, 100);
    CHECK(first.size() + rest.size() == static_cast<std::size_t>(k_wash_grid_points));
    for (const auto& p : rest)
    {
        CHECK(p.u > 0.f && p.u < 1.f && p.v > 0.f && p.v < 1.f);
    }
    CHECK(first.front().v < first.back().v);
}

TEST(car_wash_hand_wash_starts_once_per_car)
{
    CarWashSync s;
    CHECK(!s.start_hand_wash({k_no_entity, 0, 0}));
    CHECK(s.start_hand_wash({12, 0, 0}));
    CHECK(!s.start_hand_wash({12, 0, 30}));
    CHECK(!s.start_hand_wash({13, k_wash_automatic, 0}));
    CHECK(!s.start_hand_wash({14, k_wash_done, 100}));
    s.reset();
    CHECK(s.start_hand_wash({12, 0, 0}));
}
