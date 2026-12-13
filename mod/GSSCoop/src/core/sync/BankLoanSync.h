#pragma once
// Loans taken from the PC's bank tab (docs/systems/money.md, "Bank loans"). The host takes every loan with
// its own bank tab, so the money and the debt are counted once. The loan's deadline is the same event as the
// prologue loan's, which LoanSync follows.
#include "core/protocol/ActionMessages.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace gsscoop::core
{

// A client asked for a loan on its PC; args are the f32 amount of the loan it picked
// (encode_loan_amount). The reply's data is the f32 amount the host's wallet got.
inline constexpr ActionId k_action_take_loan = 181;

// The index of the loan whose amount is `asked`, if the list has one.
std::optional<std::size_t> find_loan(std::span<const float> amounts, float asked);

enum class LoanRefusal : std::uint8_t
{
    None,
    Owed,       // the bank tab only offers a loan while nothing is owed
    Running,    // a bank loan's deadline still runs
    NoSuchLoan, // not an amount from the host's loan list
};
LoanRefusal loan_refusal(float credits, bool timer_running, bool known_loan);
const char* refusal_text(LoanRefusal refusal);

} // namespace gsscoop::core
