#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/BankLoanSync.h"

#include <limits>
#include <string>
#include <vector>

using namespace gsscoop::core;

namespace
{

// Loans_DA in the game: 100, 250, 500, 1000 and 2000.
const std::vector<float> k_amounts{100.f, 250.f, 500.f, 1000.f, 2000.f};

BankLoanStateMsg state(bool timer, int hours = 0, int minutes = 0)
{
    return BankLoanStateMsg{timer, EventClock{0, hours, minutes, 0.f}};
}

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

TEST(bank_loan_host_sends_only_changes)
{
    BankLoanHost h;
    CHECK(h.observe(state(false)).has_value()); // the first reading always goes out
    CHECK(!h.observe(state(false)).has_value());
    CHECK(h.observe(state(true, 8, 0)).has_value()); // a loan was taken
    CHECK(!h.observe(state(true, 8, 0)).has_value());
    CHECK(!h.observe(BankLoanStateMsg{true, EventClock{0, 8, 0, 0.5f}}).has_value()); // time of day only
    CHECK(h.observe(state(true, 7, 59)).has_value());
    CHECK(h.observe(state(false)).has_value());
    CHECK(!h.observe(state(false, 3, 3)).has_value()); // no timer: its time doesn't count
    h.reset();
    CHECK(h.observe(state(false)).has_value());
}

TEST(bank_loan_client_spawns_follows_and_finishes)
{
    using Step = BankLoanClient::Step;
    BankLoanClient c;
    const EventClock eight{0, 8, 0, 0.f};
    CHECK(c.step(std::nullopt, 0.0) == Step::None); // host unknown
    c.on_state(state(true, 7, 30), 1.0);
    CHECK(c.step(std::nullopt, 1.0) == Step::Spawn);
    CHECK(c.step(std::nullopt, 2.0) == Step::None); // the spawn failed: not again at once
    CHECK(c.step(std::nullopt, 1.0 + BankLoanClient::k_spawn_retry) == Step::Spawn);
    CHECK(c.step(eight, 7.0) == Step::Follow);
    CHECK(c.step(EventClock{0, 7, 30, 0.25f}, 7.0) == Step::None);
    // Paid or run out on the host: the local copy ends after the grace.
    c.on_state(state(false), 10.0);
    CHECK(c.step(eight, 11.0) == Step::None);
    CHECK(c.step(eight, 10.0 + LoanTimer::k_finish_grace) == Step::Finish);
    CHECK(c.step(std::nullopt, 20.0) == Step::None);
    // A new loan later spawns again at once.
    c.on_state(state(true, 12, 0), 30.0);
    CHECK(c.step(std::nullopt, 30.0) == Step::Spawn);
    c.reset();
    CHECK(!c.host());
    CHECK(c.step(std::nullopt, 40.0) == Step::None);
}

TEST(bank_loan_client_ends_its_own_saved_loan)
{
    using Step = BankLoanClient::Step;
    BankLoanClient c;
    c.on_state(state(false), 100.0); // the host has no bank loan
    const EventClock own{0, 20, 0, 0.f};
    CHECK(c.step(own, 101.0) == Step::None);
    CHECK(c.step(own, 103.5) == Step::Finish);
}

TEST(bank_loan_state_message_round_trip)
{
    const BankLoanStateMsg sent{true, EventClock{1, 11, 42, 0.f}};
    const auto m = decode(encode(sent));
    CHECK(m.has_value() && std::holds_alternative<BankLoanStateMsg>(*m));
    if (m && std::holds_alternative<BankLoanStateMsg>(*m))
    {
        CHECK(std::get<BankLoanStateMsg>(*m) == sent);
    }
    CHECK(!state(true, -1).valid());
    CHECK(!(BankLoanStateMsg{true, EventClock{0, 1, 0, std::numeric_limits<float>::infinity()}}.valid()));
}
