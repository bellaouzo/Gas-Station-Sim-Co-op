#include "Check.h"
#include "core/sync/LotterySync.h"

#include <array>
#include <cstdint>

using namespace gsscoop::core;

namespace
{

LotteryScreenMsg running(std::int32_t seconds)
{
    return LotteryScreenMsg{1, 2, 120.f, seconds, 0, 1.f, 1, 2};
}

} // namespace

TEST(lottery_button_takes_one_known_byte)
{
    CHECK(lottery_button(std::array<std::uint8_t, 1>{4}) == LotteryButton::Yes);
    CHECK(lottery_button(std::array<std::uint8_t, 1>{6}) == LotteryButton::End);
    CHECK(!lottery_button(std::array<std::uint8_t, 1>{7}));
    CHECK(!lottery_button(std::array<std::uint8_t, 2>{1, 1}));
    CHECK(!lottery_button(std::span<const std::uint8_t>{}));
}

TEST(lottery_redraws_everything_the_first_time)
{
    const auto r = lottery_redraw(std::nullopt, running(30));
    CHECK(r.state && r.page && r.choice && r.time && r.earnings);
}

TEST(lottery_redraws_only_what_changed)
{
    auto host = running(30);
    CHECK(!lottery_redraw(host, host).any());
    host.seconds = 29;
    auto r = lottery_redraw(running(30), host);
    CHECK(r.time && !r.state && !r.page && !r.earnings);
    host.state = 2;
    host.name_index = 5;
    r = lottery_redraw(running(29), host);
    CHECK(r.state && !r.time);
    host = running(30);
    host.page = 3;
    host.choice = 0;
    r = lottery_redraw(running(30), host);
    CHECK(r.page && r.choice && !r.state);
}

TEST(lottery_running_round_never_reaches_zero_on_a_client)
{
    CHECK(lottery_for_client(running(0)).seconds == 1);
    CHECK(lottery_for_client(running(12)).seconds == 12);
    auto finished = running(0);
    finished.state = 2;
    CHECK(lottery_for_client(finished).seconds == 0);
}
