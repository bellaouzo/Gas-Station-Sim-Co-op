#include "Quests.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <algorithm>
#include <cstring>
#include <Unreal/CoreUObject/UObject/Class.hpp>
#include <Unreal/UObject.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// docs/systems/quests.md: these listen to customer, rating, time, dialogue and tank events, which the
// host's game sees for every player. The trash ones count the trash actors' OnDestroyed, and the host
// destroys its copy of every piece anyone cleans; it empties its own bin for a client's too. The tutorial
// Blueprints count decals destroyed, shelves placed, Dennis's tasks and the host's credits, all of which
// happen in the host's game as well.
constexpr const wchar_t* k_host_objectives[] = {
    L"FuelCarsObjective",
    L"CharacterTasksFinishedObjective",
    L"GainRatingObjective",
    L"WaitObjective",
    L"ChallengeObjective",
    L"ReachFuelCapacityObjective",
    L"WatchSequanceObjective",
    L"WaitForDialogToFinishObjective",
    L"ClearSmallTrashObjective",
    L"ThrowBigTrashObjective",
    L"EmptyTrashContainerObjective",
    L"MainGame_Q_19_O_03_ClearFootPrints_C",
    L"MainGame_Q_21_O_01_GetRidOfDenis_C",
    L"MainGame_Q_27_O_01_SetupShelfs_C",
    L"MainGame_Q_31_O_01_CollectMoney_C",
};

// Money, fuel in the shared tank and station events come from the host.
constexpr const wchar_t* k_reward_actions[] = {L"AddMoneyGameAction", L"AddGasStationFuelGameAction",
                                               L"SpawnEventGameAction"};

// Story events a quest starts that hold no dice of their own (Event_NewEmployee's rolls are blocked on
// clients) and that the client's own quest Blueprints look for: the power, the loan timer, the offers.
constexpr const wchar_t* k_story_events[] = {L"ElectrocityEvent_C", L"Event_LoanPrologueEnd_C", L"Event_NewEmployee_C"};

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
const Prop<RawSoftPtr> k_event_class{L"Event"};        // USpawnEventGameAction
const ObjectProp k_sequence_player{L"SequencePlayer"}; // UWatchSequanceObjective
const Prop<RawArray> k_active_events{L"ActiveEvents"}; // AGSSGameState

// FQualifiedFrameTime
struct RawFrameTime
{
    std::int32_t frame;
    float sub_frame;
    std::int32_t rate_num;
    std::int32_t rate_den;
};
static_assert(sizeof(RawFrameTime) == 16);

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

// The name a soft pointer to this class holds, found without adding it; none if the engine has no such name.
FName path_name(const std::string& class_path)
{
    return class_path.empty() ? FName() : FName(widen(class_path).c_str(), FNAME_Find);
}

bool points_at(const RawSoftPtr& soft, const FName& name)
{
    FName held;
    std::memcpy(&held, soft.asset_path, sizeof(held));
    return held == name;
}

std::int32_t index_of_objective(UObject* quest, const std::string& objective_class)
{
    const RawArray* order = k_objective_order.array(quest);
    const FName wanted = path_name(objective_class);
    if (!order || !wanted)
    {
        return -1;
    }
    const auto* items = reinterpret_cast<const RawSoftPtr*>(order->data);
    for (std::int32_t i = 0; i < order->num; ++i)
    {
        if (points_at(items[i], wanted))
        {
            return i;
        }
    }
    return -1;
}

std::wstring event_name(UObject* action)
{
    const auto soft = k_event_class.get(action);
    const std::wstring path = soft ? soft_ptr_path(*soft) : std::wstring{};
    const auto dot = path.rfind(L'.');
    return dot == std::wstring::npos ? path : path.substr(dot + 1);
}

bool event_running(UObject* game_state, const std::wstring& name)
{
    const RawArray* events = k_active_events.ptr(game_state);
    if (!events || !events->data || events->num <= 0 || events->num > 1000)
    {
        return false;
    }
    auto* const* items = reinterpret_cast<UObject* const*>(events->data);
    return std::any_of(items, items + events->num, [&](UObject* e) {
        return e && !e->IsUnreachable() && e->GetClassPrivate() && e->GetClassPrivate()->GetName() == name;
    });
}

// A story event spawns here unless this game already runs one.
bool is_reward(UObject* action, UObject* game_state)
{
    if (is_a(action, L"SpawnEventGameAction"))
    {
        const std::wstring name = event_name(action);
        const bool story = std::any_of(std::begin(k_story_events), std::end(k_story_events),
                                       [&](const wchar_t* s) { return name == s; });
        return !story || event_running(game_state, name);
    }
    return std::any_of(std::begin(k_reward_actions), std::end(k_reward_actions),
                       [&](const wchar_t* name) { return is_a(action, name); });
}

int drop_from(UObject* objective, const ArrayLayout& list, UObject* game_state)
{
    RawArray* arr = list.array(objective);
    if (!arr || arr->num <= 0)
    {
        return 0;
    }
    auto** items = reinterpret_cast<UObject**>(arr->data);
    UObject** kept_end =
        std::stable_partition(items, items + arr->num, [&](UObject* a) { return !is_reward(a, game_state); });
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
    const FName wanted = path_name(objective_class);
    if (!done || !wanted)
    {
        return false;
    }
    const auto* items = reinterpret_cast<const RawSoftPtr*>(done->data);
    return std::any_of(items, items + done->num, [&](const RawSoftPtr& p) { return points_at(p, wanted); });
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

int Quests::drop_rewards(UObject* objective, double now)
{
    UObject* game_state = m_cache.find(L"GSSGameState", now);
    return drop_from(objective, k_start_actions, game_state) + drop_from(objective, k_finish_actions, game_state);
}

std::optional<core::SequenceHold::State> Quests::sequence(UObject* objective)
{
    if (!is_a(objective, L"WatchSequanceObjective"))
    {
        return std::nullopt;
    }
    core::SequenceHold::State state;
    UObject* player = k_sequence_player.object(objective);
    state.has_player = player != nullptr;
    if (!player)
    {
        return state;
    }
    FunctionCall playing(player, STR("IsPlaying"));
    state.playing = playing.invoke() && playing.get<bool>("ReturnValue").value_or(false);
    FunctionCall duration(player, STR("GetDuration"));
    if (duration.invoke())
    {
        if (const auto t = duration.get<RawFrameTime>("ReturnValue"); t && t->rate_num > 0 && t->rate_den > 0)
        {
            state.length = (t->frame + static_cast<double>(t->sub_frame)) * t->rate_den / t->rate_num;
        }
    }
    return state;
}

} // namespace gsscoop::game
