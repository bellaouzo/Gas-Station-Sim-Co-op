#pragma once
// Loans taken from the PC's bank tab (docs/systems/money.md, "Bank loans"). The host takes every loan with
// its own bank tab, so the money and the debt are counted once; clients copy its loan timer and never run
// their own.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/LoanMessages.h"
#include "LoanSync.h"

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

// Host: says when clients need a new BankLoanState.
class BankLoanHost
{
  public:
    std::optional<BankLoanStateMsg> observe(const BankLoanStateMsg& now);
    std::optional<BankLoanStateMsg> last() const { return m_sent; }
    void reset() { m_sent.reset(); }

  private:
    std::optional<BankLoanStateMsg> m_sent;
};

// Client: the host's bank loan timer, and what the local game must do to match it.
class BankLoanClient
{
  public:
    // A failed spawn is tried again after this long.
    static constexpr double k_spawn_retry = 5.0;

    enum class Step
    {
        None,
        Spawn,  // the host's timer runs and this game has no loan event
        Follow, // set the local event's time to host().left
        Finish, // finish the local event
    };

    void on_state(const BankLoanStateMsg& state, double now);
    const std::optional<BankLoanStateMsg>& host() const { return m_host; }
    // local_left: the local loan event's time, nullopt when there is none.
    Step step(const std::optional<EventClock>& local_left, double now);

    void reset()
    {
        m_host.reset();
        m_timer.reset();
        m_spawned_at.reset();
    }

  private:
    std::optional<BankLoanStateMsg> m_host;
    LoanTimer m_timer;
    std::optional<double> m_spawned_at;
};

} // namespace gsscoop::core
