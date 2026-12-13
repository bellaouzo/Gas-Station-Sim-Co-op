#include "Check.h"
#include "core/sync/BankLoanSync.h"

#include <limits>
#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

// Loans_DA in the game: 100, 250, 500, 1000 and 2000.
const std::vector<float> k_amounts{100.f, 250.f, 500.f, 1000.f, 2000.f};

} // namespace

TEST(bank_loan_found_by_amount)
{
    CHECK(find_loan(k_amounts, 100.f) == std::optional<std::size_t>(0));
    CHECK(find_loan(k_amounts, 2000.f) == std::optional<std::size_t>(4));
    CHECK(find_loan(k_amounts, 1000.2f) == std::optional<std::size_t>(3)); // float noise
    CHECK(!find_loan(k_amounts, 300.f));
    CHECK(!find_loan(k_amounts, 0.f));
    CHECK(!find_loan(k_amounts, -100.f));
    CHECK(!find_loan(k_amounts, std::numeric_limits<float>::quiet_NaN()));
    CHECK(!find_loan({}, 100.f));
}

TEST(bank_loan_refused_while_owed_or_running)
{
    CHECK(loan_refusal(0.f, false, true) == LoanRefusal::None);
    CHECK(loan_refusal(0.004f, false, true) == LoanRefusal::None);
    CHECK(loan_refusal(-450.f, false, true) == LoanRefusal::Owed);
    CHECK(loan_refusal(-5000.f, true, true) == LoanRefusal::Owed);
    CHECK(loan_refusal(std::numeric_limits<float>::quiet_NaN(), false, true) == LoanRefusal::Owed);
    CHECK(loan_refusal(0.f, true, true) == LoanRefusal::Running);
    CHECK(loan_refusal(0.f, false, false) == LoanRefusal::NoSuchLoan);
    CHECK(std::string(refusal_text(LoanRefusal::Owed)) == "a loan is still owed");
}
