#include "Challenges.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"
#include "game/engine/ReplicaSpawn.h"

#include <Unreal/UObject.hpp>

namespace gsscoop::game::challenge
{
namespace
{

using namespace RC::Unreal;

// FQuestChallenge as the engine lays it out.
struct RawChallenge
{
    std::uint8_t stat;
    std::uint8_t pad[3];
    std::int32_t needed;
    float time_to_finish;
    std::int32_t active;
    std::int32_t award;
};
static_assert(sizeof(RawChallenge) == 0x14);

const ArrayLayout k_active{L"ActiveChallenge",
                           sizeof(RawChallenge),
                           {{L"ChallengeType", 0x0, 1},
                            {L"AmountNeeded", 0x4, 4},
                            {L"TimeToFinish", 0x8, 4},
                            {L"ActiveAmount", 0xC, 4},
                            {L"HappyAmountAwardOnComplete", 0x10, 4}}};
const Prop<UObject*> k_quest{L"ActiveQuestData"};
const Prop<UObject*> k_objective{L"ActiveObjectiveData"};
const Prop<float> k_until{L"TimeUntilChallenge"};
const Prop<float> k_left{L"TimeUntilChallengeCompletitionCheck"};
const LayoutTable k_layout{
    "challenges", {{L"/Script/GSS2.QuestChallengeManager", {&k_active, &k_quest, &k_objective, &k_until, &k_left}}}};

template <class T> bool set_param(FunctionCall& call, const char* a, const char* b, T value)
{
    return call.set<T>(a, value) || call.set<T>(b, value);
}

} // namespace

bool check_layout(std::string_view system)
{
    return game::check_layout(system, k_layout);
}

UObject* manager(UObject* game_state)
{
    return game_state ? field_object(game_state, STR("ChallengeManager")) : nullptr;
}

std::optional<core::ChallengeReading> read(UObject* m)
{
    const RawArray* arr = m ? k_active.array(m) : nullptr;
    if (!arr)
    {
        return std::nullopt;
    }
    core::ChallengeReading out;
    for (std::int32_t i = 0; arr->data && i < arr->num && out.parts.size() < core::k_max_challenge_parts; ++i)
    {
        const auto* raw = reinterpret_cast<const RawChallenge*>(k_active.entry(*arr, i));
        out.parts.push_back(core::ChallengePart{raw->stat, raw->needed, raw->time_to_finish, raw->active, raw->award});
    }
    if (!out.parts.empty())
    {
        if (k_objective.get(m).value_or(nullptr))
        {
            out.kind = core::ChallengeKind::Objective;
        }
        else if (k_quest.get(m).value_or(nullptr))
        {
            out.kind = core::ChallengeKind::Quest;
        }
        else
        {
            out.kind = core::ChallengeKind::PostGame;
        }
    }
    out.time_left = k_left.get(m).value_or(0.f);
    return out;
}

float until_next(UObject* m)
{
    return k_until.get(m).value_or(0.f);
}

bool set_until_next(UObject* m, float seconds)
{
    return k_until.set(m, seconds);
}

bool set_time_left(UObject* m, float seconds)
{
    return k_left.set(m, seconds);
}

bool clear(UObject* m)
{
    RawArray* arr = m ? k_active.array(m) : nullptr;
    if (!arr)
    {
        return false;
    }
    arr->num = 0; // the engine keeps the memory and frees it later
    return true;
}

bool start(UObject* m, UObject* game_state, const core::ChallengePart& part)
{
    const auto was = post_game_on(game_state);
    if (was == false)
    {
        set_post_game_on(game_state, true);
    }
    RawChallenge raw{part.stat, {}, part.needed, part.time_to_finish, part.active, part.award};
    FunctionCall call(m, STR("StartPostGameChallenge"));
    const bool ok = call.set<RawChallenge>("ChallengeToStart", raw) && call.invoke();
    if (was == false)
    {
        set_post_game_on(game_state, false);
    }
    return ok;
}

bool add(UObject* m, std::uint8_t stat, std::int32_t delta)
{
    FunctionCall call(m, STR("StatUpdated"));
    return set_param<std::uint8_t>(call, "StatUpdated", "NewStatUpdated", stat) &&
           call.set<std::int32_t>("ValueUpdated", delta) && call.invoke();
}

bool reset_countdown(UObject* m)
{
    FunctionCall call(m, STR("ResetTimeUntilChallenge"));
    return call.invoke();
}

void tick_on(UObject* m)
{
    FunctionCall call(m, STR("SetActorTickEnabled"));
    if (call.set<bool>("bEnabled", true))
    {
        call.invoke();
    }
}

std::optional<bool> post_game_on(UObject* game_state)
{
    return game_state ? read_bool_property(game_state, L"bPostGameChallengesCanActivate") : std::nullopt;
}

bool set_post_game_on(UObject* game_state, bool on)
{
    return game_state && write_bool_property(game_state, L"bPostGameChallengesCanActivate", on);
}

} // namespace gsscoop::game::challenge
