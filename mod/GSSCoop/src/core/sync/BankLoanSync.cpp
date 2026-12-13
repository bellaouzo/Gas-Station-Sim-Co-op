#include "BankLoanSync.h"

#include "LoanSync.h"

#include <cmath>

namespace gsscoop::core
{
namespace
{

// Loan amounts are whole numbers in the game's list; this only absorbs float noise.
constexpr float k_amount_slack = 0.5f;

} // namespace

std::optional<std::size_t> find_loan(std::span<const float> amounts, float asked)
{
    if (!std::isfinite(asked) || asked <= 0.f)
    {
        return std::nullopt;
    }
    for (std::size_t i = 0; i < amounts.size(); ++i)
    {
        if (amounts[i] > 0.f && std::fabs(amounts[i] - asked) < k_amount_slack)
        {
            return i;
        }
    }
    return std::nullopt;
}

LoanRefusal loan_refusal(float credits, bool timer_running, bool known_loan)
{
    if (!known_loan)
    {
        return LoanRefusal::NoSuchLoan;
    }
    if (!std::isfinite(credits) || std::fabs(credits) >= k_credit_epsilon)
    {
        return LoanRefusal::Owed;
    }
    return timer_running ? LoanRefusal::Running : LoanRefusal::None;
}

const char* refusal_text(LoanRefusal refusal)
{
    switch (refusal)
    {
    case LoanRefusal::None:
        return "none";
    case LoanRefusal::Owed:
        return "a loan is still owed";
    case LoanRefusal::Running:
        return "a loan deadline still runs";
    case LoanRefusal::NoSuchLoan:
        return "no such loan";
    }
    return "unknown";
}

} // namespace gsscoop::core
