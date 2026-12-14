#pragma once
// Loans: the host's credits, its loan timers and the loan biker (docs/systems/money.md, "Credits and the
// prologue loan" and "Bank loans"); part of the Message variant.
#include "EventMessages.h"
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <tuple>

namespace gsscoop::core
{

inline constexpr float k_max_credits = 100'000'000.f;

// AGSSPlayerState credits on the host (negative while the uncle's loan is owed), and the time left on
// its Event_LoanPrologueEnd_C, which bank loans run too. Sent when either changes and to joiners.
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

enum class LoanBikerStep : std::uint8_t
{
    Started = 1, // amount: the debt it came for
    Paid = 2,    // amount: what it took from the wallet
};

// The host's DE_LoanBiker_C, which comes when a loan runs out. Clients play the same scene without
// touching the wallet or the debt.
struct LoanBikerMsg
{
    static constexpr MsgType k_type = MsgType::LoanBiker;
    static constexpr Direction k_dir = Direction::ToClient;
    LoanBikerStep step{LoanBikerStep::Started};
    float amount{};

    static constexpr auto k_fields = std::tuple{&LoanBikerMsg::step, &LoanBikerMsg::amount};
    bool valid() const
    {
        if (!std::isfinite(amount) || amount < 0.f || amount > k_max_credits)
        {
            return false;
        }
        return step == LoanBikerStep::Paid || (step == LoanBikerStep::Started && amount > 0.f);
    }
};

} // namespace gsscoop::core
