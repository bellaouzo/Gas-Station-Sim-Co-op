#pragma once
// The prologue loan: the host's credits and its loan timer (docs/systems/money.md, "Credits and the
// prologue loan"); part of the Message variant.
#include "EventMessages.h"
#include "MsgType.h"

#include <cmath>
#include <tuple>

namespace gsscoop::core
{

inline constexpr float k_max_credits = 100'000'000.f;

// AGSSPlayerState credits on the host (negative while the uncle's loan is owed), and the time left on
// its Event_LoanPrologueEnd_C. Sent when either changes and to joiners.
struct LoanStateMsg
{
    static constexpr MsgType k_type = MsgType::LoanState;
    static constexpr Direction k_dir = Direction::ToClient;
    float credits{};
    bool timer{}; // the host's loan event is running
    EventClock left;

    static constexpr auto k_fields = std::tuple{&LoanStateMsg::credits, &LoanStateMsg::timer, &LoanStateMsg::left};
    bool valid() const { return std::isfinite(credits) && std::fabs(credits) <= k_max_credits && left.valid(); }
    bool operator==(const LoanStateMsg&) const = default;
};

} // namespace gsscoop::core
