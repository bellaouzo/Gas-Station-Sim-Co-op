#include "PlayerStats.h"

#include "game/engine/FunctionCall.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <Unreal/UObject.hpp>

namespace gsscoop::game::player_stats
{
namespace
{

using namespace RC::Unreal;

// FGSSStatHolder
struct RawStat
{
    std::uint8_t stat;
    std::uint8_t pad[3];
    float amount;
};
static_assert(sizeof(RawStat) == 8);

const Prop<UObject*> k_stat_keeper{L"StatKeeper"};
const ArrayLayout k_stats{L"Stats", sizeof(RawStat), {{L"StatType", 0x0, 1}, {L"Amount", 0x4, 4}}};
const LayoutTable k_layout{
    "player stats", {{L"/Script/GSS2.GSSPlayerCharacter", {&k_stat_keeper}}, {L"/Script/GSS2.StatKeeper", {&k_stats}}}};

} // namespace

void check_layout(std::string_view system)
{
    game::check_layout(system, k_layout);
}

UObject* keeper(UObject* character)
{
    return k_stat_keeper.object(character);
}

core::StatValues read(UObject* keeper)
{
    core::StatValues out{};
    const RawArray* arr = keeper ? k_stats.array(keeper) : nullptr;
    for (std::int32_t i = 0; arr && arr->data && i < arr->num; ++i)
    {
        const auto* raw = reinterpret_cast<const RawStat*>(k_stats.entry(*arr, i));
        if (raw->stat < out.size() && !out[raw->stat])
        {
            out[raw->stat] = raw->amount;
        }
    }
    return out;
}

float* slot(UObject* keeper, std::uint8_t stat)
{
    RawArray* arr = keeper ? k_stats.array(keeper) : nullptr;
    for (std::int32_t i = 0; arr && arr->data && i < arr->num; ++i)
    {
        auto* raw = reinterpret_cast<RawStat*>(k_stats.entry(*arr, i));
        if (raw->stat == stat)
        {
            return &raw->amount;
        }
    }
    return nullptr;
}

bool add(UObject* keeper, std::uint8_t stat, float amount)
{
    FunctionCall call(keeper, STR("AddValue"));
    return call.valid() && call.set<std::uint8_t>("Stat", stat) && call.set<float>("AddedValue", amount) &&
           call.invoke();
}

bool add_held(UObject* keeper, std::uint8_t stat, float amount)
{
    float* count = slot(keeper, stat);
    const float before = count ? *count : 0.f;
    if (count)
    {
        *count = core::held_value(stat, amount, before);
    }
    const bool ok = add(keeper, stat, amount);
    // Found again: AddValue doesn't grow the array, but nothing promises that.
    if (float* after = count ? slot(keeper, stat) : nullptr)
    {
        *after = before;
    }
    return ok;
}

} // namespace gsscoop::game::player_stats
