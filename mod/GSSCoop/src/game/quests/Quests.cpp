#include "Quests.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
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

template <class T> T* field(UObject* obj, const wchar_t* name)
{
    return obj ? obj->GetValuePtrByPropertyNameInChain<T>(name) : nullptr;
}

UObject* object_field(UObject* obj, const wchar_t* name)
{
    auto** p = field<UObject*>(obj, name);
    return p ? *p : nullptr;
}

std::string path_of(UObject* obj)
{
    return obj ? narrow(obj->GetPathName()) : std::string{};
}

std::int32_t index_of_quest(UObject* line, UObject* quest)
{
    const auto* order = field<RawArray>(line, STR("QuestOrder"));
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
    const auto* order = field<RawArray>(quest, STR("ObjectiveOrder"));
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

int drop_from(UObject* objective, const wchar_t* list)
{
    auto* arr = field<RawArray>(objective, list);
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
    const auto* lines = field<RawArray>(subsystem, STR("ActiveQuestLines"));
    if (!lines)
    {
        return out;
    }
    auto** items = reinterpret_cast<UObject**>(lines->data);
    for (std::int32_t i = 0; i < lines->num; ++i)
    {
        UObject* active = items[i];
        UObject* data = object_field(active, STR("ActiveQuestLineData"));
        if (!data)
        {
            continue;
        }
        UObject* quest = object_field(active, STR("ActiveQuestData"));
        UObject* objective = object_field(active, STR("ActiveObjective"));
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
            const auto* progress = field<std::int32_t>(objective, STR("CurrentProgress"));
            const auto* max = field<std::int32_t>(objective, STR("MaxProgress"));
            l.progress = progress ? std::clamp(*progress, 0, core::k_max_quest_progress) : 0;
            l.max = max ? std::clamp(*max, 0, core::k_max_quest_progress) : 0;
        }
        const auto* followed = field<std::uint8_t>(active, STR("bIsQuestLineFollowed"));
        l.followed = followed && *followed != 0;
        out.push_back(std::move(live));
    }
    return out;
}

bool Quests::finished(const std::string& objective_class, double now)
{
    const auto* done = field<RawArray>(m_cache.find(L"QuestSubsystem", now), STR("FinishedObjectives"));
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
    if (const auto* current_max = field<std::int32_t>(objective, STR("MaxProgress"));
        current_max && *current_max != max)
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
    return drop_from(objective, STR("StartActions")) + drop_from(objective, STR("FinishActions"));
}

} // namespace gsscoop::game
