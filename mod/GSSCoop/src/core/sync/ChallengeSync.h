#pragma once
// Timed challenges, the host's (docs/systems/quests.md, "Implemented: challenges"). The host sends what its
// AQuestChallengeManager runs; a client's manager counts nothing itself and is moved to the host's state.
#include "core/protocol/QuestMessages.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gsscoop::core
{

struct ChallengeReading
{
    ChallengeKind kind{};
    std::vector<ChallengePart> parts;
    float time_left{};
};

// Whether two challenges are the same one: kind, and each part's stat and amount needed.
bool same_challenge(ChallengeKind a_kind, const std::vector<ChallengePart>& a, ChallengeKind b_kind,
                    const std::vector<ChallengePart>& b);

class ChallengeBroadcast
{
  public:
    static constexpr double k_timer_every = 3.0; // a running timer is sent again this often

    std::optional<ChallengeStateMsg> observe(const ChallengeReading& reading, double now);
    const std::optional<ChallengeStateMsg>& last() const { return m_sent; }
    void clear() { *this = ChallengeBroadcast{}; }

  private:
    std::optional<ChallengeStateMsg> m_sent;
    double m_sent_at{};
    std::uint32_t m_serial{};
};

struct ChallengeStep
{
    enum class Kind : std::uint8_t
    {
        Clear,  // empty the local challenge without finishing it
        Start,  // StartPostGameChallenge(part)
        Add,    // StatUpdated(stat, delta)
        Timer,  // set the post-game timer to time
        Finish, // let the local post-game challenge end now, with the amounts it has
    };
    Kind kind{};
    ChallengePart part;
    std::int32_t delta{};
    float time{};
};

inline constexpr float k_challenge_timer_floor = 0.5f; // a client's timer never runs out before the host's
inline constexpr float k_challenge_timer_slack = 0.5f;

// The steps that bring a client's manager to the host's challenge. host_age is how long ago the host sent
// it; started is the serial this client last started, so a challenge it already finished isn't started again.
std::vector<ChallengeStep> plan_challenge(const ChallengeReading& local, const ChallengeStateMsg& host, double host_age,
                                          std::uint32_t started);

std::string challenge_text(ChallengeKind kind, const std::vector<ChallengePart>& parts, float time_left);

} // namespace gsscoop::core
