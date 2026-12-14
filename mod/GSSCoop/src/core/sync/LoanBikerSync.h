#pragma once
// The loan biker (docs/systems/money.md, "Bank loans"): the host's scene plays on every client, while the
// wallet and the debt stay the host's.
#include "core/protocol/LoanMessages.h"

#include <optional>
#include <utility>

namespace gsscoop::core
{

// Host: what clients hear of its loan biker.
class BikerHost
{
  public:
    // Its biker started and read these credits. Started when there is a debt for it to collect.
    std::optional<LoanBikerMsg> started(float credits);
    // One run of its graph, with the wallet read around it. Paid once per scene, when the wallet dropped.
    std::optional<LoanBikerMsg> ran(float money_before, float money_after);
    bool active() const { return m_active; }
    void reset() { *this = {}; }

  private:
    bool m_active{};
    bool m_paid{};
};

inline constexpr double k_biker_start_wait = 120.0; // a requested scene that hasn't started by then is dropped
inline constexpr double k_biker_pay_delay = 1.0;    // the game's own Delay before the thief widget
inline constexpr double k_biker_max_length = 300.0; // a scene that never reached its payment is dropped

// Client: plays the host's loan biker here, and keeps every biker of this game away from the money.
class BikerScene
{
  public:
    enum class Init
    {
        Ours,  // the scene the host's biker asked for
        Extra, // any other: this game's own, or a second one
    };

    // The host's biker came for this debt. False while a scene is already waiting or playing here.
    bool request(float debt, double now);
    // True once per request: add the biker's event display now.
    bool take_add() { return std::exchange(m_add_due, false); }
    // A biker's InitializeEventDisplay ran here.
    Init init(double now);
    // What a biker's own GetCredits should return: the host's debt for the first read of ours (its check
    // that something is owed), 0 for every other read, so nothing is paid or forgiven here.
    float credits_read(bool ours);
    void paid(float amount) { m_paid = amount; }
    // Ours reached its payment, which is skipped here.
    bool pay_reached(double now);
    // True once, k_biker_pay_delay after the payment: show the thief widget and end the scene.
    bool take_widget(double now);
    // What the widget shows: what the host's biker took, or before that is known, what it will take.
    float taken(std::optional<float> money, std::optional<float> credits) const;
    // Ours finished its display. False when no scene was playing.
    bool finished();
    // Drops a request that never started or a scene that never paid. True when one was dropped.
    bool expire(double now);

    bool waiting() const { return m_stage == Stage::Requested; }
    bool playing() const { return m_stage == Stage::Playing || m_stage == Stage::Paying; }
    float debt() const { return m_debt; }
    void reset() { *this = {}; }

  private:
    enum class Stage
    {
        Idle,
        Requested,
        Playing,
        Paying,
    };

    Stage m_stage{Stage::Idle};
    float m_debt{};
    double m_since{};
    bool m_add_due{};
    bool m_read{}; // ours has read its credits once
    std::optional<float> m_paid;
};

} // namespace gsscoop::core
