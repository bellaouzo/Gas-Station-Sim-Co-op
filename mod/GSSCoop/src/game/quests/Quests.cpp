#include "Quests.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <algorithm>
#include <cstring>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// docs/systems/quests.md: these listen to customer, rating, time, dialogue and tank events, which the
// host's game sees for every player. The trash ones count the trash actors' OnDestroyed, and the host
// destroys its copy of every piece anyone cleans.
constexpr const wchar_t* k_host_objectives[] = {
    L"FuelCarsObjective",        L"CharacterTasksFinishedObjective",
    L"GainRatingObjective",      L"WaitObjective",
    L"ChallengeObjective",       L"ReachFuelCapacityObjective",
    L"WatchSequanceObjective",   L"WaitForDialogToFinishObjective",
    L"ClearSmallTrashObjective", L"ThrowBigTrashObjective",
};

// Money, fuel in the shared tank and station events come from the host.
constexpr const wchar_t* k_reward_actions[] = {L"AddMoneyGameAction", L"AddGasStationFuelGameAction",
                                               L"SpawnEventGameAction"};

using ObjectProp = Prop<UObject*>;
// UQuestSubsystem
const ArrayLayout k_active_lines{L"ActiveQuestLines", sizeof(UObject*)};
const ArrayLayout k_finished_objectives{L"FinishedObjectives", sizeof(RawSoftPtr)};
// UActiveQuestLine
const ObjectProp k_line_data{L"ActiveQuestLineData"};
const ObjectProp k_quest_data{L"ActiveQuestData"};
const ObjectProp k_objective_data{L"ActiveObjective"};
const Prop<bool> k_followed{L"bIsQuestLineFollowed"};
const ArrayLayout k_quest_order{L"QuestOrder", sizeof(UObject*)};           // UQuestLineBase
const ArrayLayout k_objective_order{L"ObjectiveOrder", sizeof(RawSoftPtr)}; // UQuestBase
const ArrayLayout k_start_actions{L"StartActions", sizeof(UObject*)};       // UObjectiveBase
const ArrayLayout k_finish_actions{L"FinishActions", sizeof(UObject*)};
const Prop<std::int32_t> k_progress{L"CurrentProgress"};
const Prop<std::int32_t> k_max_progress{L"MaxProgress"};

std::string path_of(UObject* obj)
{
    return obj ? narrow(obj->GetPathName()) : std::string{};
}

std::int32_t index_of_quest(UObject* line, UObject* quest)
{
    const RawArray* order = k_quest_order.array(line);
    if (!order || !quest)
    {
        return -1;
    }
    auto** items = reinterpret_cast<UObject**>(order->data);
    for (std::int32_t i = 0; i < order->num; ++i)
    {
        if (items[i] == quest)
        {
            return i;
        }
    }
    return -1;
}

std::int32_t index_of_objective(UObject* quest, const std::string& objective_class)
{
    const RawArray* order = k_objective_order.array(quest);
    if (!order || objective_class.empty())
    {
        return -1;
    }
    const std::wstring wanted = widen(objective_class);
    const auto* items = reinterpret_cast<const RawSoftPtr*>(order->data);
    for (std::int32_t i = 0; i < order->num; ++i)
    {
        if (soft_ptr_path(items[i]) == wanted)
        {
            return i;
        }
    }
    return -1;
}

bool is_reward(UObject* action)
{
    return std::any_of(std::begin(k_reward_actions), std::end(k_reward_actions),
                       [&](const wchar_t* name) { return is_a(action, name); });
}

int drop_from(UObject* objective, const ArrayLayout& list)
{
    RawArray* arr = list.array(objective);
    if (!arr || arr->num <= 0)
    {
        return 0;
    }
    auto** items = reinterpret_cast<UObject**>(arr->data);
    UObject** kept_end = std::stable_partition(items, items + arr->num, [](UObject* a) { return !is_reward(a); });
    const int dropped = static_cast<int>(items + arr->num - kept_end);
    // The capacity stays, so the engine still frees the same block.
    arr->num -= dropped;
    return dropped;
}

} // namespace

std::string short_name(const std::string& path)
{
    const auto dot = path.rfind('.');
    return dot == std::string::npos ? path : path.substr(dot + 1);
}

std::vector<Quests::Live> Quests::read(double now)
{
    std::vector<Live> out;
    UObject* subsystem = m_cache.find(L"QuestSubsystem", now);
    const RawArray* lines = k_active_lines.array(subsystem);
    if (!lines)
    {
        return out;
    }
    auto** items = reinterpret_cast<UObject**>(lines->data);
    for (std::int32_t i = 0; i < lines->num; ++i)
    {
        UObject* active = items[i];
        UObject* data = k_line_data.object(active);
        if (!data)
        {
            continue;
        }
        UObject* quest = k_quest_data.object(active);
        UObject* objective = k_objective_data.object(active);
        Live live;
        live.objective = objective;
        core::QuestLine& l = live.line;
        l.line = path_of(data);
        l.quest = path_of(quest);
        l.objective = objective ? class_path(objective) : std::string{};
        l.quest_index = index_of_quest(data, quest);
        l.objective_index = index_of_objective(quest, l.objective);
        if (counts(objective))
        {
            l.progress = std::clamp(k_progress.get(objective).value_or(0), 0, core::k_max_quest_progress);
            l.max = std::clamp(k_max_progress.get(objective).value_or(0), 0, core::k_max_quest_progress);
        }
        l.followed = k_followed.get(active).value_or(false);
        out.push_back(std::move(live));
    }
    return out;
}

bool Quests::finished(const std::string& objective_class, double now)
{
    const RawArray* done = k_finished_objectives.array(m_cache.find(L"QuestSubsystem", now));
    if (!done || objective_class.empty())
    {
        return false;
    }
    const std::wstring wanted = widen(objective_class);
    const auto* items = reinterpret_cast<const RawSoftPtr*>(done->data);
    return std::any_of(items, items + done->num, [&](const RawSoftPtr& p) { return soft_ptr_path(p) == wanted; });
}

bool Quests::counts(UObject* objective)
{
    return is_a(objective, L"CountableObjectiveBase");
}

bool Quests::host_decides(UObject* objective)
{
    return std::any_of(std::begin(k_host_objectives), std::end(k_host_objectives),
                       [&](const wchar_t* name) { return is_a(objective, name); });
}

bool Quests::set_progress(UObject* objective, std::int32_t progress, std::int32_t max, bool anim)
{
    if (const auto current_max = k_max_progress.get(objective); current_max && *current_max != max)
    {
        FunctionCall set_max(objective, STR("SetObjectiveMaxProgress"));
        if (!set_max.set<std::int32_t>("NewMaxProgress", max) || !set_max.invoke())
        {
            return false;
        }
    }
    FunctionCall call(objective, STR("SetObjectiveProgress"));
    return call.set<std::int32_t>("NewProgress", progress) && call.set<bool>("bShowUpdateAnim", anim) && call.invoke();
}

bool Quests::add_progress(UObject* objective, std::int32_t added)
{
    FunctionCall call(objective, STR("AddObjectiveProgress"));
    return call.set<std::int32_t>("AddedProgress", added) && call.set<bool>("bShowUpdateAnim", true) && call.invoke();
}

bool Quests::finish(UObject* objective)
{
    FunctionCall call(objective, STR("FinishObjective"));
    return call.invoke();
}

int Quests::drop_rewards(UObject* objective)
{
    return drop_from(objective, k_start_actions) + drop_from(objective, k_finish_actions);
}

} // namespace gsscoop::game
