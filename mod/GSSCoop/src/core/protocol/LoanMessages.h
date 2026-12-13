#pragma once
// Loans: the host's credits and its loan timers (docs/systems/money.md, "Credits and the prologue loan"
// and "Bank loans"); part of the Message variant.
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

// The time left on the host's Event_LoanEnd_C, the deadline of a loan taken from the PC's bank tab. Sent
// when it starts, stops or a minute passes, and to joiners. The debt itself is in LoanState.
struct BankLoanStateMsg
{
    static constexpr MsgType k_type = MsgType::BankLoanState;
    static constexpr Direction k_dir = Direction::ToClient;
    bool timer{}; // the host's bank loan event is running
    EventClock left;

    static constexpr auto k_fields = std::tuple{&BankLoanStateMsg::timer, &BankLoanStateMsg::left};
    bool valid() const { return left.valid(); }
    bool operator==(const BankLoanStateMsg&) const = default;
};

} // namespace gsscoop::core
