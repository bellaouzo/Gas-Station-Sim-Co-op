#pragma once
// The prologue loan (docs/systems/money.md, "Credits and the prologue loan"). The host's credits and loan
// timer are the only real ones: clients copy them, undo any change their own game makes, and ask the host
// to take their loan payments.
#include "core/protocol/ActionMessages.h"
#include "core/protocol/LoanMessages.h"

#include <optional>
#include <span>
#include <string>

namespace gsscoop::core
{

// A client paid the loan on its PC; args are the f32 amount it asked to pay. The reply's data is the f32
// amount the host took.
inline constexpr ActionId k_action_pay_loan = 180;

inline constexpr float k_credit_epsilon = 0.01f;

Bytes encode_loan_amount(float amount);
// Rejects anything but a positive number up to k_max_credits.
std::optional<float> decode_loan_amount(std::span<const std::uint8_t> data);

// What a payment may take: never more than is owed or more than the wallet holds. 0 when nothing is owed.
float loan_payment(float asked, float credits, float money);

// What the game's own PlayerState:PayLoan left undone, to be done by hand. It should take `paid` from the
// wallet and add it to the credits; if it changed only one side, the other gets the same amount, and if
// it changed neither, both get `paid`.
struct LoanPayFix
{
    float take_money{};
    float add_credits{};
};
LoanPayFix loan_pay_fix(float paid, float money_before, float money_after, float credits_before, float credits_after);

// A loan event's time left as sent: no negative parts, a finite time of day.
EventClock loan_time_left(EventClock left);
// "30h 05m", as the loan timer widget counts.
std::string loan_clock_text(const EventClock& left);

// Host: says when clients need a new LoanState.
class LoanHost
{
  public:
    // The state to broadcast, if it differs from the last one sent.
    std::optional<LoanStateMsg> observe(const LoanStateMsg& now);
    std::optional<LoanStateMsg> last() const { return m_sent; }
    void reset() { m_sent.reset(); }

  private:
    std::optional<LoanStateMsg> m_sent;
};

// Client: what a local loan event must do to match the host's.
class LoanTimer
{
  public:
    // A local loan event left running this long after the host's ended (or while the host has none) is
    // finished here, so a copy spawned a moment before the host's isn't cut short.
    static constexpr double k_finish_grace = 3.0;

    enum class Step
    {
        None,
        Follow,  // set the local event's time to the host's
        Finish,  // finish the local event
        Missing, // the host's timer runs, but this game has no loan event
    };

    void on_state(bool timer, const EventClock& left, double now);
    // local_left: the local loan event's time, nullopt when there is none.
    Step step(const std::optional<EventClock>& local_left, double now) const;
    void reset() { *this = {}; }

  private:
    bool m_known{};
    bool m_timer{};
    EventClock m_left;
    double m_no_timer_since{};
};

// Client: the host's latest state, and what the local game must do to match it.
class LoanClient
{
  public:
    static constexpr double k_finish_grace = LoanTimer::k_finish_grace;
    // A missing loan event is spawned only after this long, so the game's own one (a quest's, during the
    // prologue) can turn up first, and a failed spawn is tried again after the same time.
    static constexpr double k_spawn_wait = 5.0;

    enum class TimerStep
    {
        None,
        Spawn,  // the host's timer runs and this game has no loan event
        Follow, // set the local event's time to the host's
        Finish, // finish the local event
    };

    void on_state(const LoanStateMsg& state, double now);
    const std::optional<LoanStateMsg>& host() const { return m_host; }

    // How much to add to the local credits to match the host's; nullopt when they match or the host's
    // value isn't known yet.
    std::optional<float> credit_fix(float local) const;
    // local_left: the local loan event's time, nullopt when there is none.
    TimerStep timer(const std::optional<EventClock>& local_left, double now);

    void reset()
    {
        m_host.reset();
        m_timer.reset();
        m_missing_since.reset();
    }

  private:
    std::optional<LoanStateMsg> m_host;
    LoanTimer m_timer;
    std::optional<double> m_missing_since; // since when, or since the last spawn
};

} // namespace gsscoop::core
