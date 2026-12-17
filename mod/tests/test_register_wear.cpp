#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/session/MessageRouter.h"
#include "core/sync/RegisterWearSync.h"

#include <limits>
#include <map>
#include <variant>

using namespace gsscoop::core;

TEST(register_wear_host_sends_each_change_once)
{
    RegisterWearSync s;
    std::map<NetId, RegisterWear> now{{3, {100.f, 100.f, false}}};
    CHECK_EQ(s.changed(now).size(), std::size_t{1});
    CHECK(s.changed(now).empty());
    now[3].current = 99.5f;
    CHECK_EQ(s.changed(now).size(), std::size_t{1});
    now[3].current += 0.0001f; // below a step
    CHECK(s.changed(now).empty());
    now[3].critical = true; // the flag alone is a change
    CHECK_EQ(s.changed(now).size(), std::size_t{1});
    s.resend(3);
    CHECK_EQ(s.changed(now).size(), std::size_t{1});
}

TEST(register_wear_client_reports_nothing_before_the_host_value)
{
    RegisterWearSync s;
    CHECK(!s.observe(3, 100.f, 0.0).has_value());
    CHECK(!s.observe(3, 90.f, 0.2).has_value()); // only a new baseline
    s.on_host(3, {90.f, 100.f, false});
    CHECK(!s.observe(3, 90.f, 0.4).has_value());
    const auto delta = s.observe(3, 88.f, 0.6);
    CHECK(delta.has_value() && *delta == -2.f);
    CHECK(!s.observe(3, 88.f, 0.8).has_value());
}

TEST(register_wear_client_holds_its_own_change_then_takes_the_host)
{
    RegisterWearSync s;
    s.on_host(3, {50.f, 100.f, true});
    CHECK(!s.observe(3, 50.f, 0.0).has_value());
    // The sponge here: every poll reports its part.
    CHECK(s.observe(3, 55.f, 1.0).has_value());
    CHECK(s.observe(3, 60.f, 1.2).has_value());
    const RegisterWear local{60.f, 100.f, false};
    // An older echo of the host's must not pull it back while it changes.
    s.on_host(3, {55.f, 100.f, false});
    CHECK(!s.due(3, local, 1.4, 1.0).has_value());
    CHECK(!s.due(3, local, 2.1, 1.0).has_value());
    // The echo of the last report matches, so nothing is applied.
    s.on_host(3, {60.f, 100.f, false});
    CHECK(!s.due(3, local, 2.4, 1.0).has_value());
}

TEST(register_wear_client_is_holding_while_its_own_change_is_fresh)
{
    RegisterWearSync s;
    CHECK(!s.holding(3, 0.0, 1.0)); // never read
    s.on_host(3, {50.f, 100.f, false});
    s.observe(3, 50.f, 0.0);
    CHECK(!s.holding(3, 0.5, 1.0)); // read, but this game changed nothing
    s.observe(3, 55.f, 1.0);
    CHECK(s.holding(3, 1.5, 1.0));
    CHECK(!s.holding(3, 2.0, 1.0));
    CHECK(!s.holding(4, 1.5, 1.0));
}

TEST(register_wear_client_takes_a_host_change_and_does_not_echo_it)
{
    RegisterWearSync s;
    s.on_host(3, {100.f, 100.f, false});
    CHECK(!s.observe(3, 100.f, 0.0).has_value());
    CHECK(!s.due(3, {100.f, 100.f, false}, 0.2, 1.0).has_value());
    // The host scanned.
    s.on_host(3, {97.f, 100.f, false});
    const auto due = s.due(3, {100.f, 100.f, false}, 0.4, 1.0);
    CHECK(due.has_value() && due->current == 97.f);
    s.applied(3, 97.f);
    CHECK(!s.observe(3, 97.f, 0.6).has_value());
    CHECK(!s.due(3, {97.f, 100.f, false}, 0.6, 1.0).has_value());
}

TEST(register_wear_no_host_value_means_nothing_due)
{
    RegisterWearSync s;
    CHECK(!s.due(3, {10.f, 100.f, false}, 5.0, 1.0).has_value());
    CHECK(!s.host_wear(3).has_value());
    s.on_host(3, {10.f, 100.f, false});
    CHECK(s.host_wear(3).has_value());
    s.clear();
    CHECK(!s.host_wear(3).has_value());
}

TEST(register_wear_target_stays_in_range)
{
    CHECK_EQ(wear_target(50.f, -10.f, 100.f), 40.f);
    CHECK_EQ(wear_target(5.f, -10.f, 100.f), 0.f);
    CHECK_EQ(wear_target(95.f, 10.f, 100.f), 100.f);
    CHECK_EQ(wear_target(95.f, 10.f, 0.f), 105.f);
}

TEST(register_wear_messages_reject_bad_values)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(!(RegisterWearMsg{0, 1.f, 100.f, false}.valid()));
    CHECK(!(RegisterWearMsg{1, -1.f, 100.f, false}.valid()));
    CHECK(!(RegisterWearMsg{1, nan, 100.f, false}.valid()));
    CHECK(!(RegisterWearMsg{1, 1.f, 1e9f, false}.valid()));
    CHECK((RegisterWearMsg{1, 0.f, 100.f, true}.valid()));
    CHECK(!(RegisterWornMsg{1, 0.f, false}.valid()));
    CHECK(!(RegisterWornMsg{1, nan, false}.valid()));
    CHECK(!(RegisterWornMsg{0, -3.f, false}.valid()));
    CHECK(!(RegisterWornMsg{1, 1e9f, false}.valid()));
    CHECK((RegisterWornMsg{1, -3.f, false}.valid()));
    CHECK(!(RegisterWornMsg{1, -3.f, false, RegisterLook{{{}, {{"", 1.f}}}, {}}}.valid()));
    CHECK(!(RegisterWornMsg{1, -3.f, false, RegisterLook{{{}, {{"Dirt", nan}}}, {}}}.valid()));
    CHECK((RegisterWearMsg{1, 0.f, 100.f, true, RegisterLook{{{}, {{"Dirt", 1.f}}}, {}}}.valid()));
}

TEST(register_dirt_keeps_only_parameters_that_are_not_belt_motion)
{
    CHECK(dirt_param("Dirt"));
    CHECK(dirt_param("DirtAmount"));
    CHECK(!dirt_param("BeltSpeed"));
    CHECK(!dirt_param("PanU"));
    CHECK(!dirt_param("UV_Offset"));
    MaterialLook look{{{"ScrollTint", 0.f, 0.f, 0.f, 1.f}, {"Grime", 0.5f, 0.4f, 0.3f, 1.f}},
                      {{"Speed", 2.f}, {"Dirt", 0.7f}}};
    const MaterialLook kept = dirt_only(look);
    CHECK_EQ(kept.colors.size(), std::size_t{1});
    CHECK_EQ(kept.scalars.size(), std::size_t{1});
    CHECK_EQ(kept.scalars[0].name, std::string("Dirt"));
}

TEST(register_wear_messages_go_the_right_way)
{
    CHECK(direction_of<RegisterWearMsg>() == Direction::ToClient);
    CHECK(direction_of<RegisterWornMsg>() == Direction::ToHost);
}

TEST(register_wear_round_trips)
{
    const RegisterWornMsg in{7, 12.25f, true};
    const auto out = decode(encode(Message{in}));
    const auto* msg = out ? std::get_if<RegisterWornMsg>(&*out) : nullptr;
    CHECK(msg != nullptr);
    if (msg)
    {
        CHECK_EQ(msg->station, NetId{7});
        CHECK_EQ(msg->delta, 12.25f);
        CHECK(msg->critical);
    }
}
