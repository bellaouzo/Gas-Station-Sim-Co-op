#include "LocalAchievements.h"

#include "game/engine/ActorRead.h"
#include "game/engine/FunctionCall.h"
#include "game/engine/Log.h"
#include "game/engine/ObjectLookup.h"
#include "game/players/LocalPlayer.h"

#include <format>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

namespace gsscoop::game
{
namespace
{

using namespace RC::Unreal;

// GSSFunctionLibrary:GetAchievementManager, the first AchievementManager in the world.
UObject* achievement_manager()
{
    UObject* library = find_object_as<UObject>(STR("/Script/GSS2.Default__GSSFunctionLibrary"));
    FunctionCall call(library, STR("GetAchievementManager"));
    if (!call.set<UObject*>("WorldContextObject", find_local_controller()) || !call.invoke())
    {
        return nullptr;
    }
    UObject* manager = call.get<UObject*>("ReturnValue").value_or(nullptr);
    return live_actor(manager) ? manager : nullptr;
}

} // namespace

bool LocalAchievements::grant(const std::string& name, const std::string& why)
{
    if (!core::is_achievement(name) || m_ledger.granted(name))
    {
        return false;
    }
    UObject* manager = achievement_manager();
    FunctionCall call(manager, STR("NativeHandleAchievement"));
    const std::wstring wide = widen(name);
    if (!manager || !call.set<FName>("AchievementToTrigger", FName(wide.c_str(), FNAME_Add)) || !call.invoke())
    {
        log_warn(m_system, std::format("couldn't grant achievement {} for {}: no achievement manager or "
                                       "NativeHandleAchievement here",
                                       name, why));
        return false;
    }
    m_ledger.first(name);
    log_info(m_system, std::format("granted achievement {} to this player for {}", name, why));
    return true;
}

} // namespace gsscoop::game
