#pragma once
// Quest lines, objectives and their progress (docs/systems/quests.md); part of the Message variant.
#include "MsgType.h"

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

} // namespace gsscoop::core
