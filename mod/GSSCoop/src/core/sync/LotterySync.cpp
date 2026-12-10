#include "LotterySync.h"

namespace gsscoop::core
{

const char* lottery_button_name(LotteryButton button)
{
    switch (button)
    {
    case LotteryButton::Left:
        return "left";
    case LotteryButton::Right:
        return "right";
    case LotteryButton::Start:
        return "start";
    case LotteryButton::Cancel:
        return "cancel";
    case LotteryButton::Yes:
        return "yes";
    case LotteryButton::No:
        return "no";
    case LotteryButton::End:
        return "end";
    }
    return "?";
}

std::optional<LotteryButton> lottery_button(std::span<const std::uint8_t> args)
{
    if (args.size() != 1 || args[0] >= k_lottery_buttons)
    {
        return std::nullopt;
    }
    return static_cast<LotteryButton>(args[0]);
}

LotteryRedraw lottery_redraw(const std::optional<LotteryScreenMsg>& shown, const LotteryScreenMsg& host)
{
    if (!shown)
    {
        return {true, true, true, true, true};
    }
    LotteryRedraw r;
    r.state = shown->state != host.state || shown->preset != host.preset || shown->name_index != host.name_index;
    r.page = shown->page != host.page;
    r.choice = shown->choice != host.choice;
    r.time = shown->seconds != host.seconds;
    r.earnings = shown->earnings != host.earnings;
    return r;
}

LotteryScreenMsg lottery_for_client(LotteryScreenMsg host)
{
    if (host.state == k_lottery_running && host.seconds < 1)
    {
        host.seconds = 1;
    }
    return host;
}

} // namespace gsscoop::core
