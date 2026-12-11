#include "LevelUpCutscene.h"

#include "game/building/MapUnlocks.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/Prop.h"
#include "game/engine/RawTypes.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <Unreal/Core/Containers/Map.hpp>
#include <Unreal/CoreUObject/UObject/UnrealType.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <vector>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

constexpr const char* k_system = "economy";

// FPopularityRewardData: MapsToUnlock (TArray<FName>), MapsToRemove, then EventToDisplay (a class).
constexpr std::int32_t k_reward_size = 0x28;
constexpr std::size_t k_reward_event = 0x20;

const Prop<std::int32_t> k_renown_level{L"RenownLevel"};
const Prop<UObject*> k_awards{L"PopularityAwardsData"};

std::string first_name(const RawArray& names)
{
    if (!names.data || names.num <= 0)
    {
        return {};
    }
    FName name;
    std::memcpy(&name, names.data, sizeof(name));
    return narrow(name.ToString());
}

} // namespace

void LevelUpCutscene::reset()
{
    m_watch.reset();
    m_singletons.clear();
    m_redrawn = false;
}

void LevelUpCutscene::tick(double now)
{
    if (m_redrawn)
    {
        m_redrawn = false;
        if (const auto level = k_renown_level.get(m_singletons.find(L"RenownPopularity", now)))
        {
            m_watch.observe(*level, now);
        }
    }
    const auto level = m_watch.waiting();
    if (!level)
    {
        return;
    }
    const auto found = reward(*level, now);
    if (!found)
    {
        log_verbose(k_system, std::format("popularity level {} has no level-up display", *level));
        m_watch.drop();
        return;
    }
    if (m_watch.due(found->map.empty() || map_here(found->map, now), now))
    {
        play(*level, found->event, now);
    }
}

std::optional<LevelUpCutscene::Reward> LevelUpCutscene::reward(std::int32_t level, double now)
{
    UObject* awards = k_awards.object(m_singletons.find(L"GSSWorldSettings", now));
    FProperty* prop = awards ? awards->GetPropertyByNameInChain(STR("RewardPerLevel")) : nullptr;
    auto* map_prop = prop && prop->IsA<FMapProperty>() ? static_cast<FMapProperty*>(prop) : nullptr;
    FProperty* key = map_prop ? map_prop->GetKeyProp() : nullptr;
    FProperty* value = map_prop ? map_prop->GetValueProp() : nullptr;
    if (!key || !value || key->GetSize() != sizeof(std::int32_t) || value->GetSize() != k_reward_size)
    {
        if (!m_layout_logged)
        {
            m_layout_logged = true;
            log_error(k_system, "PopularityAwardsData.RewardPerLevel is not laid out as expected; clients won't "
                                "play popularity level-ups");
        }
        return std::nullopt;
    }
    const FScriptMapLayout layout =
        FScriptMap::GetScriptLayout(key->GetSize(), key->GetMinAlignment(), value->GetSize(), value->GetMinAlignment());
    const auto* rewards = prop->ContainerPtrToValuePtr<FScriptMap>(awards);
    for (std::int32_t i = 0; rewards && i < rewards->GetMaxIndex(); ++i)
    {
        if (!rewards->IsValidIndex(i))
        {
            continue;
        }
        const auto* pair = static_cast<const std::uint8_t*>(rewards->GetData(i, layout));
        std::int32_t found_level{};
        std::memcpy(&found_level, pair, sizeof(found_level));
        if (found_level != level)
        {
            continue;
        }
        const std::uint8_t* data = pair + layout.ValueOffset;
        Reward out;
        std::memcpy(&out.event, data + k_reward_event, sizeof(out.event));
        if (!out.event)
        {
            return std::nullopt;
        }
        out.map = first_name(*reinterpret_cast<const RawArray*>(data));
        return out;
    }
    return std::nullopt;
}

bool LevelUpCutscene::map_here(const std::string& map, double now)
{
    const std::vector<std::string> unlocked = MapUnlocks::unlocked(m_singletons.find(L"GSSGameState", now));
    return std::find(unlocked.begin(), unlocked.end(), map) != unlocked.end();
}

void LevelUpCutscene::play(std::int32_t level, UObject* event, double now)
{
    FunctionCall call(m_singletons.find(L"GSSGameState", now), STR("AddEventDisplay"));
    if (!call.set<UObject*>("NewEventDisplay", event) || !call.invoke())
    {
        log_warn(k_system, std::format("could not play the host's popularity level-up {} here", level));
        return;
    }
    ++m_played;
    log_info(k_system, std::format("played the host's popularity level-up {} here", level));
}

} // namespace gsscoop::game
