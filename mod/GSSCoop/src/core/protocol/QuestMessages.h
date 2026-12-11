#pragma once
// Quest lines, objectives and their progress (docs/systems/quests.md); part of the Message variant.
#include "MsgType.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace gsscoop::core
{

inline constexpr std::int32_t k_max_quest_progress = 1'000'000;
inline constexpr std::int32_t k_max_quest_step = 1000;

// One running quest line as the host's UQuestSubsystem has it. Paths are the line and quest data assets
// and the objective's class. The indices are the quest's place in the line's QuestOrder and the
// objective's in the quest's ObjectiveOrder, -1 when not found there (retroactive quests).
struct QuestLine
{
    std::string line;
    std::string quest;
    std::string objective; // empty between objectives
    std::int32_t quest_index{-1};
    std::int32_t objective_index{-1};
    std::int32_t progress{};
    std::int32_t max{}; // 0 for an objective that doesn't count
    bool followed{};

    static constexpr auto k_fields =
        std::tuple{&QuestLine::line,        &QuestLine::quest,           &QuestLine::objective,
                   &QuestLine::quest_index, &QuestLine::objective_index, &QuestLine::progress,
                   &QuestLine::max,         &QuestLine::followed};
    bool valid() const
    {
        return !line.empty() && quest_index >= -1 && objective_index >= -1 && progress >= 0 &&
               progress <= k_max_quest_progress && max >= 0 && max <= k_max_quest_progress;
    }

    bool operator==(const QuestLine&) const = default;
};

// Every quest line the host runs. Sent when any of them changes and to joiners.
struct QuestStateMsg
{
    static constexpr MsgType k_type = MsgType::QuestState;
    static constexpr Direction k_dir = Direction::ToClient;
    std::vector<QuestLine> lines;

    static constexpr auto k_fields = std::tuple{&QuestStateMsg::lines};
};

// A client's own game advanced an objective it can't finish itself: added counts toward a counting
// objective, done finishes any other. The host applies it to its own copy if that objective is current.
struct QuestReportMsg
{
    static constexpr MsgType k_type = MsgType::QuestReport;
    static constexpr Direction k_dir = Direction::ToHost;
    std::string objective;
    std::int32_t added{};
    bool done{};

    static constexpr auto k_fields =
        std::tuple{&QuestReportMsg::objective, &QuestReportMsg::added, &QuestReportMsg::done};
    bool valid() const { return !objective.empty() && added >= 0 && added <= k_max_quest_step && (added > 0 || done); }
};

inline constexpr std::size_t k_max_challenge_parts = 8;
inline constexpr std::uint8_t k_max_gss_stat = 27; // EGSS_Stat has 28 values
inline constexpr float k_max_challenge_time = 100'000.f;

// What AQuestChallengeManager runs: a timed post-game challenge, a quest-line objective's challenge or an
// old quest's.
enum class ChallengeKind : std::uint8_t
{
    None,
    PostGame,
    Objective,
    Quest,
};

// One FQuestChallenge: reach `needed` of the stat, `active` so far.
struct ChallengePart
{
    std::uint8_t stat{};
    std::int32_t needed{};
    float time_to_finish{};
    std::int32_t active{};
    std::int32_t award{}; // popularity on success

    static constexpr auto k_fields =
        std::tuple{&ChallengePart::stat, &ChallengePart::needed, &ChallengePart::time_to_finish, &ChallengePart::active,
                   &ChallengePart::award};
    bool valid() const
    {
        return stat <= k_max_gss_stat && needed >= 0 && needed <= k_max_quest_progress && active >= 0 &&
               active <= k_max_quest_progress && std::isfinite(time_to_finish) && time_to_finish >= 0.f &&
               time_to_finish <= k_max_challenge_time && std::abs(award) <= k_max_quest_progress;
    }
    bool operator==(const ChallengePart&) const = default;
};

// The host's running challenge. Sent when it starts, ends or counts, every few seconds while a timed one
// runs, and to joiners.
struct ChallengeStateMsg
{
    static constexpr MsgType k_type = MsgType::ChallengeState;
    static constexpr Direction k_dir = Direction::ToClient;
    std::uint32_t serial{}; // a new number for each challenge the host starts
    ChallengeKind kind{};
    std::vector<ChallengePart> parts;
    float time_left{}; // a timed post-game challenge's seconds left

    static constexpr auto k_fields = std::tuple{&ChallengeStateMsg::serial, &ChallengeStateMsg::kind,
                                                &ChallengeStateMsg::parts, &ChallengeStateMsg::time_left};
    bool valid() const
    {
        return kind <= ChallengeKind::Quest && parts.size() <= k_max_challenge_parts &&
               (kind == ChallengeKind::None) == parts.empty() && std::isfinite(time_left) && time_left >= 0.f &&
               time_left <= k_max_challenge_time;
    }
};

} // namespace gsscoop::core
