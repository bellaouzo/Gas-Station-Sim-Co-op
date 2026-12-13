#include "Check.h"
#include "core/protocol/Protocol.h"
#include "core/sync/LoanSync.h"

#include <cstdint>
#include <limits>
#include <vector>

using namespace gsscoop::core;

namespace
{

LoanStateMsg state(float credits, bool timer, int hours = 0, int minutes = 0)
{
    return LoanStateMsg{credits, timer, EventClock{0, hours, minutes, 0.f}};
}

} // namespace

TEST(loan_amount_round_trip)
{
    const auto a = decode_loan_amount(encode_loan_amount(1250.5f));
    CHECK(a.has_value() && *a == 1250.5f);
    CHECK(!decode_loan_amount(encode_loan_amount(0.f)));
    CHECK(!decode_loan_amount(encode_loan_amount(-5.f)));
    CHECK(!decode_loan_amount(encode_loan_amount(std::numeric_limits<float>::quiet_NaN())));
    CHECK(!decode_loan_amount(encode_loan_amount(k_max_credits * 2.f)));
    Bytes padded = encode_loan_amount(10.f);
    padded.push_back(0);
    CHECK(!decode_loan_amount(padded));
    CHECK(!decode_loan_amount(Bytes{1, 2}));
}

TEST(loan_payment_is_capped_by_debt_and_wallet)
{
    CHECK_NEAR(loan_payment(1000.f, -5000.f, 3000.f), 1000.f, 0.001);
    CHECK_NEAR(loan_payment(6000.f, -5000.f, 9000.f), 5000.f, 0.001); // never more than is owed
    CHECK_NEAR(loan_payment(4000.f, -5000.f, 1500.f), 1500.f, 0.001); // never more than the wallet
    CHECK_EQ(loan_payment(100.f, 0.f, 9000.f), 0.f);                  // nothing owed
    CHECK_EQ(loan_payment(100.f, 250.f, 9000.f), 0.f);
    CHECK_EQ(loan_payment(100.f, -5000.f, 0.f), 0.f);
    CHECK_EQ(loan_payment(100.f, -5000.f, -20.f), 0.f);
    CHECK_EQ(loan_payment(std::numeric_limits<float>::quiet_NaN(), -5000.f, 10.f), 0.f);
}

TEST(loan_pay_fix_does_what_the_game_left_undone)
{
    // The game moved both: nothing left to do.
    auto f = loan_pay_fix(500.f, 2000.f, 1500.f, -5000.f, -4500.f);
    CHECK_EQ(f.take_money, 0.f);
    CHECK_EQ(f.add_credits, 0.f);
    // Only the credits moved: the wallet pays what the credits got.
    f = loan_pay_fix(500.f, 2000.f, 2000.f, -5000.f, -4600.f);
    CHECK_NEAR(f.take_money, 400.f, 0.001);
    CHECK_EQ(f.add_credits, 0.f);
    // Only the wallet moved.
    f = loan_pay_fix(500.f, 2000.f, 1500.f, -5000.f, -5000.f);
    CHECK_EQ(f.take_money, 0.f);
    CHECK_NEAR(f.add_credits, 500.f, 0.001);
    // Neither moved: both by hand.
    f = loan_pay_fix(500.f, 2000.f, 2000.f, -5000.f, -5000.f);
    CHECK_NEAR(f.take_money, 500.f, 0.001);
    CHECK_NEAR(f.add_credits, 500.f, 0.001);
}

TEST(loan_host_sends_only_changes)
{
    LoanHost h;
    CHECK(h.observe(state(-5000.f, true, 6, 0)).has_value());
    CHECK(!h.observe(state(-5000.f, true, 6, 0)).has_value());
    CHECK(!h.observe(state(-5000.004f, true, 6, 0)).has_value()); // float noise
    CHECK(h.observe(state(-5000.f, true, 5, 59)).has_value());    // a game minute passed
    CHECK(h.observe(state(-4000.f, true, 5, 59)).has_value());    // paid
    CHECK(h.observe(state(-4000.f, false)).has_value());          // the timer ended
    CHECK(!h.observe(state(-4000.f, false, 1, 2)).has_value());   // no timer: its time doesn't count
    h.reset();
    CHECK(h.observe(state(-4000.f, false)).has_value());
}

TEST(loan_client_matches_the_host_credits)
{
    LoanClient c;
    CHECK(!c.credit_fix(-5000.f)); // host unknown: leave it
    c.on_state(state(-5000.f, true, 6, 0), 1.0);
    CHECK(!c.credit_fix(-5000.f));
    const auto up = c.credit_fix(0.f);
    CHECK(up.has_value() && *up == -5000.f);
    const auto down = c.credit_fix(-10000.f); // the client's own quest took the loan again
    CHECK(down.has_value() && *down == 5000.f);
    CHECK(!c.credit_fix(std::numeric_limits<float>::quiet_NaN()));
    c.reset();
    CHECK(!c.credit_fix(0.f));
}

TEST(loan_client_follows_the_host_timer)
{
    using Step = LoanClient::TimerStep;
    LoanClient c;
    const EventClock six{0, 6, 0, 0.f};
    CHECK(c.timer(six, 0.0) == Step::None); // host unknown
    c.on_state(state(-5000.f, true, 5, 30), 1.0);
    CHECK(c.timer(std::nullopt, 1.0) == Step::None); // the game's own event may still turn up
    CHECK(c.timer(std::nullopt, 1.0 + LoanClient::k_spawn_wait) == Step::Spawn);
    CHECK(c.timer(std::nullopt, 7.0) == Step::None); // the spawn failed: not again at once
    CHECK(c.timer(std::nullopt, 6.0 + LoanClient::k_spawn_wait) == Step::Spawn);
    CHECK(c.timer(six, 1.0) == Step::Follow);
    CHECK(c.timer(EventClock{0, 5, 30, 0.25f}, 1.0) == Step::None);
    // The host's timer ends: the local one is finished after the grace.
    c.on_state(state(-2000.f, false), 10.0);
    CHECK(c.timer(EventClock{0, 5, 30, 0.f}, 11.0) == Step::None);
    CHECK(c.timer(EventClock{0, 5, 30, 0.f}, 10.0 + LoanClient::k_finish_grace) == Step::Finish);
    CHECK(c.timer(std::nullopt, 20.0) == Step::None);
    // A later state without a timer doesn't restart the grace.
    c.on_state(state(-1000.f, false), 30.0);
    CHECK(c.timer(six, 30.0) == Step::Finish);
    // A bank loan taken after the prologue, with no event here: spawned after the wait.
    c.on_state(state(-200.f, true, 8, 0), 40.0);
    CHECK(c.timer(std::nullopt, 40.0) == Step::None);
    CHECK(c.timer(std::nullopt, 40.0 + LoanClient::k_spawn_wait) == Step::Spawn);
    c.reset();
    CHECK(c.timer(std::nullopt, 50.0) == Step::None);
}

TEST(loan_client_grace_starts_with_the_first_state)
{
    using Step = LoanClient::TimerStep;
    LoanClient c;
    c.on_state(state(0.f, false), 100.0);
    const EventClock early{0, 6, 0, 0.f}; // spawned here just before the host's
    CHECK(c.timer(early, 101.0) == Step::None);
    c.on_state(state(0.f, true, 6, 0), 101.5);
    CHECK(c.timer(early, 105.0) == Step::None);
}

TEST(loan_state_message_round_trip)
{
    const LoanStateMsg sent{-3500.25f, true, EventClock{0, 4, 17, 0.f}};
    const auto m = decode(encode(sent));
    CHECK(m.has_value() && std::holds_alternative<LoanStateMsg>(*m));
    if (m && std::holds_alternative<LoanStateMsg>(*m))
    {
        CHECK(std::get<LoanStateMsg>(*m) == sent);
    }
    CHECK(!state(std::numeric_limits<float>::infinity(), false).valid());
    CHECK(!state(k_max_credits * 2.f, false).valid());
    CHECK(!state(0.f, true, -1).valid());
}

TEST(loan_time_left_is_never_negative)
{
    const EventClock left = loan_time_left(EventClock{-1, 5, -3, std::numeric_limits<float>::quiet_NaN()});
    CHECK(left == (EventClock{0, 5, 0, 0.f}));
    CHECK(loan_clock_text(EventClock{1, 6, 5, 0.f}) == "30h 05m");
    CHECK(loan_clock_text(EventClock{}) == "0h 00m");
}
